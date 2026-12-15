$input v_texcoord0

// Qualcomm Snapdragon Game Super Resolution 2, 2-pass fragment variant, pass 1 "convert" (sgsr/v2/include/glsl_2_pass_fs/sgsr2_convert.fs, snapdragon-gsr
// d926f074bcb9d714e179f1ce0fcb9ee2eeb5074e) in bgfx shader language for NUE. Changes: textureGather(depth) is four clamped texel reads with the same footprint and
// component order; the pixel comes from the interpolated coordinate floored (one fragment per render pixel); inverted depth is read as 1 - d (Qualcomm's note:
// swap min/max, which is the same); the motion is NUE's (render pixels, current minus previous) scaled to Qualcomm's clip-space motion, always present, so
// Qualcomm's fallback that reprojects depth with clipToPrevClip (camera matrices NUE does not have) is not used. Output: motion, depth clip, 0.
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

SAMPLER2D(s_depth, 0);
SAMPLER2D(s_motion, 1);

float load_depth(vec2 p)
{
	float d = texelFetch(s_depth, clamp_texel(p, RENDER_SIZE), 0).x;
	return INVERTED_DEPTH > 0.5 ? 1.0 - d : d;
}

// textureGather(depth) at the texel corner c: x = (c.x-1, c.y), y = (c.x, c.y), z = (c.x, c.y-1), w = (c.x-1, c.y-1).
vec4 gather_depth(vec2 c)
{
	return vec4(load_depth(c + vec2(-1.0, 0.0)), load_depth(c), load_depth(c + vec2(0.0, -1.0)), load_depth(c + vec2(-1.0, -1.0)));
}

void main()
{
	vec2 InputPos = floor(v_texcoord0 * RENDER_SIZE);   // gatherCoord = texCoord - 0.5 / renderSize = the corner at InputPos

	vec4 btmLeft = gather_depth(InputPos);
	vec4 btmRight = gather_depth(InputPos + vec2(2.0, 0.0));
	vec4 topLeft = gather_depth(InputPos + vec2(0.0, 2.0));
	vec4 topRight = gather_depth(InputPos + vec2(2.0, 2.0));
	float maxC = min(min(min(btmLeft.z, btmRight.w), topLeft.y), topRight.x);

	float depthclip = 0.0;
	if (maxC < 1.0 - 1.0e-05)
	{
		float btmLeft4 = min(min(min(btmLeft.y, btmLeft.x), btmLeft.z), btmLeft.w);
		float btmRight4 = min(min(min(btmRight.y, btmRight.x), btmRight.z), btmRight.w);
		float topLeft4 = min(min(min(topLeft.y, topLeft.x), topLeft.z), topLeft.w);
		float topRight4 = min(min(min(topRight.y, topRight.x), topRight.z), topRight.w);

		float Wdepth = 0.0;
		float Ksep = 1.37e-05;
		float Kfov = FOV_HOR;
		float diagonal_length = length(RENDER_SIZE);
		float Ksep_Kfov_diagonal = Ksep * Kfov * diagonal_length;

		float Depthsep = Ksep_Kfov_diagonal * (1.0 - maxC);
		float EPSILON = 1.19e-07;
		Wdepth += clamp((Depthsep / (abs(maxC - btmLeft4) + EPSILON)), 0.0, 1.0);
		Wdepth += clamp((Depthsep / (abs(maxC - btmRight4) + EPSILON)), 0.0, 1.0);
		Wdepth += clamp((Depthsep / (abs(maxC - topLeft4) + EPSILON)), 0.0, 1.0);
		Wdepth += clamp((Depthsep / (abs(maxC - topRight4) + EPSILON)), 0.0, 1.0);
		depthclip = clamp(1.0 - Wdepth * 0.25, 0.0, 1.0);
	}

	vec2 motion = texelFetch(s_motion, clamp_texel(InputPos, RENDER_SIZE), 0).xy * MOTION_TO_CLIP;
	gl_FragColor = vec4(motion, depthclip, 0.0);
}
