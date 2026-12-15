$input v_texcoord0

// Qualcomm Snapdragon Game Super Resolution 2, 2-pass fragment variant, pass 2 "upscale" (sgsr/v2/include/glsl_2_pass_fs/sgsr2_upscale.fs, snapdragon-gsr
// d926f074bcb9d714e179f1ce0fcb9ee2eeb5074e) in bgfx shader language for NUE, full precision. Changes: texelFetch of the colour clamps its coordinate; the output
// pixel comes from the interpolated coordinate floored; Qualcomm's corner taps behind `if (false)` are left out; on a reset the history reads as 0 (the
// history target starts uninitialised on Vulkan: a NaN there survives Qualcomm's mix(history, colour, 1) and made runs differ); the result keeps alpha 1. The output is the
// history of the next frame (sgsr2.cpp ping-pongs two of them and copies the result into the caller's target).
//
// Copyright (c) 2024, Qualcomm Innovation Center, Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are met:
//
// 1. Redistributions of source code must retain the above copyright notice,
//    this list of conditions and the following disclaimer.
//
// 2. Redistributions in binary form must reproduce the above copyright notice,
//    this list of conditions and the following disclaimer in the documentation
//    and/or other materials provided with the distribution.
//
// 3. Neither the name of the copyright holder nor the names of its contributors
//    may be used to endorse or promote products derived from this software
//    without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
// AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
// ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE
// LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
// CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
// SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
// INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
// CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
// ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
// POSSIBILITY OF SUCH DAMAGE.
//
// SPDX-License-Identifier: BSD-3-Clause

#include "sgsr2_common.sh"

SAMPLER2D(s_prev_output, 0);   // bilinear, clamp
SAMPLER2D(s_mdc, 1);           // bilinear, clamp: motion, depth clip (convert pass)
SAMPLER2D(s_input_color, 2);   // point

float FastLanczos(float base)
{
	float y = base - 1.0;
	float y2 = y * y;
	float y_temp = 0.75 * y + y2;
	return y_temp * y2;
}

vec3 load_color(vec2 p)
{
	return texelFetch(s_input_color, clamp_texel(p, RENDER_SIZE), 0).xyz;
}

void main()
{
	float Biasmax_viewportXScale = SCALE_RATIO.x;
	float scalefactor = SCALE_RATIO.y;

	vec2 Hruv = (floor(v_texcoord0 * OUTPUT_SIZE) + vec2_splat(0.5)) * OUTPUT_RCP;

	vec2 Jitteruv;
	Jitteruv.x = clamp(Hruv.x + (JITTER.x * RENDER_RCP.x), 0.0, 1.0);
	Jitteruv.y = clamp(Hruv.y + (JITTER.y * RENDER_RCP.y), 0.0, 1.0);

	vec2 InputPos = floor(Jitteruv * RENDER_SIZE);

	vec3 mda = texture2DLod(s_mdc, Jitteruv, 0.0).xyz;
	vec2 Motion = mda.xy;

	vec2 PrevUV;
	PrevUV.x = clamp(-0.5 * Motion.x + Hruv.x, 0.0, 1.0);
	PrevUV.y = clamp(-0.5 * Motion.y + Hruv.y, 0.0, 1.0);

	float depthfactor = mda.z;

	vec3 HistoryColor = texture2DLod(s_prev_output, PrevUV, 0.0).xyz;
	if (RESET > 0.5) HistoryColor = vec3_splat(0.0);

	/////upsample and compute box
	vec4 Upsampledcw = vec4_splat(0.0);
	float biasmax = Biasmax_viewportXScale;
	float biasmin = max(1.0, 0.3 + 0.3 * biasmax);
	float biasfactor = 0.25 * depthfactor;
	float kernelbias = mix(biasmax, biasmin, biasfactor);
	float motion_viewport_len = length(Motion * OUTPUT_SIZE);
	float curvebias = mix(-2.0, -3.0, clamp(motion_viewport_len * 0.02, 0.0, 1.0));

	vec3 rectboxcenter = vec3_splat(0.0);
	vec3 rectboxvar = vec3_splat(0.0);
	float rectboxweight = 0.0;
	vec2 srcpos = InputPos + vec2_splat(0.5) - JITTER;

	kernelbias *= 0.5;
	float kernelbias2 = kernelbias * kernelbias;
	vec2 srcpos_srcOutputPos = srcpos - Hruv * RENDER_SIZE;
	vec3 rectboxmin;
	vec3 rectboxmax;
	vec3 topMid = load_color(InputPos + vec2(0.0, 1.0));
	{
		vec3 samplecolor = topMid;
		vec2 baseoffset = srcpos_srcOutputPos + vec2(0.0, 1.0);
		float baseoffset_dot = dot(baseoffset, baseoffset);
		float base = clamp(baseoffset_dot * kernelbias2, 0.0, 1.0);
		float weight = FastLanczos(base);
		Upsampledcw += vec4(samplecolor * weight, weight);
		float boxweight = exp(baseoffset_dot * curvebias);
		rectboxmin = samplecolor;
		rectboxmax = samplecolor;
		vec3 wsample = samplecolor * boxweight;
		rectboxcenter += wsample;
		rectboxvar += (samplecolor * wsample);
		rectboxweight += boxweight;
	}
	vec3 rightMid = load_color(InputPos + vec2(1.0, 0.0));
	{
		vec3 samplecolor = rightMid;
		vec2 baseoffset = srcpos_srcOutputPos + vec2(1.0, 0.0);
		float baseoffset_dot = dot(baseoffset, baseoffset);
		float base = clamp(baseoffset_dot * kernelbias2, 0.0, 1.0);
		float weight = FastLanczos(base);
		Upsampledcw += vec4(samplecolor * weight, weight);
		float boxweight = exp(baseoffset_dot * curvebias);
		rectboxmin = min(rectboxmin, samplecolor);
		rectboxmax = max(rectboxmax, samplecolor);
		vec3 wsample = samplecolor * boxweight;
		rectboxcenter += wsample;
		rectboxvar += (samplecolor * wsample);
		rectboxweight += boxweight;
	}
	vec3 leftMid = load_color(InputPos + vec2(-1.0, 0.0));
	{
		vec3 samplecolor = leftMid;
		vec2 baseoffset = srcpos_srcOutputPos + vec2(-1.0, 0.0);
		float baseoffset_dot = dot(baseoffset, baseoffset);
		float base = clamp(baseoffset_dot * kernelbias2, 0.0, 1.0);
		float weight = FastLanczos(base);
		Upsampledcw += vec4(samplecolor * weight, weight);
		float boxweight = exp(baseoffset_dot * curvebias);
		rectboxmin = min(rectboxmin, samplecolor);
		rectboxmax = max(rectboxmax, samplecolor);
		vec3 wsample = samplecolor * boxweight;
		rectboxcenter += wsample;
		rectboxvar += (samplecolor * wsample);
		rectboxweight += boxweight;
	}
	vec3 centerMid = load_color(InputPos + vec2(0.0, 0.0));
	{
		vec3 samplecolor = centerMid;
		vec2 baseoffset = srcpos_srcOutputPos + vec2(0.0, 0.0);
		float baseoffset_dot = dot(baseoffset, baseoffset);
		float base = clamp(baseoffset_dot * kernelbias2, 0.0, 1.0);
		float weight = FastLanczos(base);
		Upsampledcw += vec4(samplecolor * weight, weight);
		float boxweight = exp(baseoffset_dot * curvebias);
		rectboxmin = min(rectboxmin, samplecolor);
		rectboxmax = max(rectboxmax, samplecolor);
		vec3 wsample = samplecolor * boxweight;
		rectboxcenter += wsample;
		rectboxvar += (samplecolor * wsample);
		rectboxweight += boxweight;
	}
	vec3 btmMid = load_color(InputPos + vec2(0.0, -1.0));
	{
		vec3 samplecolor = btmMid;
		vec2 baseoffset = srcpos_srcOutputPos + vec2(0.0, -1.0);
		float baseoffset_dot = dot(baseoffset, baseoffset);
		float base = clamp(baseoffset_dot * kernelbias2, 0.0, 1.0);
		float weight = FastLanczos(base);
		Upsampledcw += vec4(samplecolor * weight, weight);
		float boxweight = exp(baseoffset_dot * curvebias);
		rectboxmin = min(rectboxmin, samplecolor);
		rectboxmax = max(rectboxmax, samplecolor);
		vec3 wsample = samplecolor * boxweight;
		rectboxcenter += wsample;
		rectboxvar += (samplecolor * wsample);
		rectboxweight += boxweight;
	}

	rectboxweight = 1.0 / rectboxweight;
	rectboxcenter *= rectboxweight;
	rectboxvar *= rectboxweight;
	rectboxvar = sqrt(abs(rectboxvar - rectboxcenter * rectboxcenter));

	Upsampledcw.xyz = clamp(Upsampledcw.xyz / Upsampledcw.w, rectboxmin - vec3_splat(0.075), rectboxmax + vec3_splat(0.075));
	Upsampledcw.w = Upsampledcw.w * (1.0 / 3.0);

	float baseupdate = 1.0 - depthfactor;
	baseupdate = min(baseupdate, mix(baseupdate, Upsampledcw.w * 10.0, clamp(10.0 * motion_viewport_len, 0.0, 1.0)));
	baseupdate = min(baseupdate, mix(baseupdate, Upsampledcw.w, clamp(motion_viewport_len * 0.05, 0.0, 1.0)));
	float basealpha = baseupdate;

	float EPSILON = 1.192e-07;
	float boxscale = max(depthfactor, clamp(motion_viewport_len * 0.05, 0.0, 1.0));
	float boxsize = mix(scalefactor, 1.0, boxscale);
	vec3 sboxvar = rectboxvar * boxsize;
	vec3 boxmin = rectboxcenter - sboxvar;
	vec3 boxmax = rectboxcenter + sboxvar;
	rectboxmax = min(rectboxmax, boxmax);
	rectboxmin = max(rectboxmin, boxmin);

	vec3 clampedcolor = clamp(HistoryColor, rectboxmin, rectboxmax);
	float startLerpValue = MIN_LERP;
	if ((abs(mda.x) + abs(mda.y)) > 0.000001) startLerpValue = 0.0;
	bool outside = any(greaterThan(rectboxmin, HistoryColor)) || any(greaterThan(HistoryColor, rectboxmax));
	float lerpcontribution = outside ? startLerpValue : 1.0;

	HistoryColor = mix(clampedcolor, HistoryColor, clamp(lerpcontribution, 0.0, 1.0));
	float basemin = min(basealpha, 0.1);
	basealpha = mix(basemin, basealpha, clamp(lerpcontribution, 0.0, 1.0));

	////blend color
	float alphasum = max(EPSILON, basealpha + Upsampledcw.w);
	float alpha = clamp(Upsampledcw.w / alphasum + RESET, 0.0, 1.0);

	Upsampledcw.xyz = mix(HistoryColor, Upsampledcw.xyz, alpha);

	gl_FragColor = vec4(Upsampledcw.xyz, 1.0);
}
