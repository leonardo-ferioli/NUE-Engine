$input v_texcoord0

// Qualcomm Snapdragon Game Super Resolution 1 (SGSR 1), the "mobile" one-pass upscaler, Qualcomm's original version: sgsr/v1/include/glsl/
// sgsr1_shader_mobile.frag (snapdragon-gsr d926f074bcb9d714e179f1ce0fcb9ee2eeb5074e; the HLSL header sgsr1_mobile.h there is the other, edge-direction era
// formula) in bgfx shader language for NUE, full precision, operation mode 1 (RGBA, green as luma), edge threshold 8/255. Changes: Qualcomm's textureGather (GatherGreen) stays a gather on Direct3D / Vulkan / Metal and becomes four texel reads on OpenGL / GLES 3.0; the source position
// is the exact integer destination pixel (upscale_common.sh source_pos) instead of the interpolated texture coordinate; EdgeSharpness comes from SHARP
// (1 + nue_upscale_desc.sharpness: 1..2, Qualcomm's default 2). reference.h: sgsr1_pixel().
//
// Copyright (c) 2025, Qualcomm Innovation Center, Inc. All rights reserved.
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

#include "upscale_common.sh"

#define SGSR_EDGE_THRESHOLD (8.0 / 255.0)

// textureGather(green) at the texel corner c (integer, in texels): x = (c.x-1, c.y), y = (c.x, c.y), z = (c.x, c.y-1), w = (c.x-1, c.y-1).
// Direct3D, Vulkan (SPIR-V) and Metal: one hardware gather, as Qualcomm's shader does (an edge pixel reads 4 gathers + 1 bilinear tap instead of 16 + 1:
// what matters on a phone). The sample point is the exact texel corner, half a texel away from where the gather's footprint changes, so it picks the same
// four texels as the reads below. OpenGL 3.3 / GLES 3.0 have no gather: four texel reads (texel centres through the bilinear sampler).
vec4 gather_green(vec2 c)
{
#if BGFX_SHADER_LANGUAGE_HLSL || BGFX_SHADER_LANGUAGE_SPIRV || BGFX_SHADER_LANGUAGE_METAL
	return textureGather(s_color, c * SRC_RCP, 1);
#else
	return vec4(fetch_texel(c + vec2(-1.0, 0.0)).g, fetch_texel(c).g, fetch_texel(c + vec2(0.0, -1.0)).g, fetch_texel(c + vec2(-1.0, -1.0)).g);
#endif
}

float fast_lanczos2(float x)
{
	float wA = x - 4.0;
	float wB = x * wA - wA;
	wA *= wA;
	return wB * wA;
}

vec2 weight_y(float dx, float dy, float c, float stdv)
{
	float x = ((dx * dx) + (dy * dy)) * 0.55 + clamp(abs(c) * stdv, 0.0, 1.0);
	float w = fast_lanczos2(x);
	return vec2(w, w * c);
}

void main()
{
	vec2 sp = source_pos(v_texcoord0);   // = uv * src - 0.5 of Qualcomm's shader
	vec4 pix = vec4(texture2DLod(s_color, (sp + vec2_splat(0.5)) * SRC_RCP, 0.0).rgb, 0.0);   // bilinear (the host binds a linear sampler)

	vec2 imgCoord = sp + vec2(0.0, 1.0);   // uv * size + (-0.5, 0.5)
	vec2 imgCoordPixel = floor(imgCoord);
	vec2 pl = imgCoord - imgCoordPixel;
	vec4 left = gather_green(imgCoordPixel);

	float edgeVote = abs(left.z - left.y) + abs(pix.g - left.y) + abs(pix.g - left.z);
	if (edgeVote > SGSR_EDGE_THRESHOLD)
	{
		vec2 c = imgCoordPixel + vec2(1.0, 0.0);
		vec4 right = gather_green(c + vec2(1.0, 0.0));
		vec4 upDown;
		upDown.xy = gather_green(c + vec2(0.0, -1.0)).wz;
		upDown.zw = gather_green(c + vec2(0.0, 1.0)).yx;

		float mean = (left.y + left.z + right.x + right.w) * 0.25;
		left = left - vec4_splat(mean);
		right = right - vec4_splat(mean);
		upDown = upDown - vec4_splat(mean);
		pix.w = pix.g - mean;

		float sum = (abs(left.x) + abs(left.y) + abs(left.z) + abs(left.w)) + (abs(right.x) + abs(right.y) + abs(right.z) + abs(right.w))
		          + (abs(upDown.x) + abs(upDown.y) + abs(upDown.z) + abs(upDown.w));
		float stdv = 2.181818 / sum;

		vec2 aWY = weight_y(pl.x, pl.y + 1.0, upDown.x, stdv);
		aWY += weight_y(pl.x - 1.0, pl.y + 1.0, upDown.y, stdv);
		aWY += weight_y(pl.x - 1.0, pl.y - 2.0, upDown.z, stdv);
		aWY += weight_y(pl.x, pl.y - 2.0, upDown.w, stdv);
		aWY += weight_y(pl.x + 1.0, pl.y - 1.0, left.x, stdv);
		aWY += weight_y(pl.x, pl.y - 1.0, left.y, stdv);
		aWY += weight_y(pl.x, pl.y, left.z, stdv);
		aWY += weight_y(pl.x + 1.0, pl.y, left.w, stdv);
		aWY += weight_y(pl.x - 1.0, pl.y - 1.0, right.x, stdv);
		aWY += weight_y(pl.x - 2.0, pl.y - 1.0, right.y, stdv);
		aWY += weight_y(pl.x - 2.0, pl.y, right.z, stdv);
		aWY += weight_y(pl.x - 1.0, pl.y, right.w, stdv);

		float finalY = aWY.y / aWY.x;
		float max4 = max(max(left.y, left.z), max(right.x, right.w));
		float min4 = min(min(left.y, left.z), min(right.x, right.w));
		finalY = clamp(SHARP * finalY, min4, max4);

		float deltaY = finalY - pix.w;
		deltaY = clamp(deltaY, -23.0 / 255.0, 23.0 / 255.0);   // smooth high contrast input
		pix.rgb = clamp(pix.rgb + vec3_splat(deltaY), 0.0, 1.0);
	}
	gl_FragColor = vec4(pix.rgb, 1.0);
}
