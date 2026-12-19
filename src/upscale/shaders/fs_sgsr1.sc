$input v_texcoord0

// Qualcomm Snapdragon Game Super Resolution 1 (SGSR 1), the "mobile" one-pass upscaler, Qualcomm's original version: sgsr/v1/include/glsl/
// sgsr1_shader_mobile.frag (snapdragon-gsr d926f074bcb9d714e179f1ce0fcb9ee2eeb5074e; the HLSL header sgsr1_mobile.h there is the other, edge-direction era
// formula) in bgfx shader language for NUE, 16-bit values on Vulkan (see Precision below), operation mode 1 (RGBA, green as luma), edge threshold 8/255. Changes: Qualcomm's textureGather (GatherGreen) stays a gather on Direct3D / Vulkan / Metal and becomes four texel reads on OpenGL / GLES 3.0; the source position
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

// Precision (the user's decision, 2026-12-18: "Autorizo SGRS en fp16", knowing some pixels change by about 1/255): colours, weights and sums in 16-bit
// floats where the GPU honours it, positions and texture coordinates in 32 bits, as Qualcomm's original GLSL (precision mediump float; highp coordinates).
//   Vulkan (SPIR-V): min16float = RelaxedPrecision (247 decorations in the compiled shader); a Mali / Adreno GPU may run it in 16 bits, a desktop
//   driver keeps 32 (the AMD one here does: same pixels as before).
//   Metal and GLES: asked for (min16float / mediump), but bgfx's shaderc goes through SPIRV-Cross, which writes float / highp: 32 bits there (checked
//   on the compiled shaders, 2026-12-18).
//   Direct3D: 32 bits (unchanged).
#if BGFX_SHADER_LANGUAGE_SPIRV || BGFX_SHADER_LANGUAGE_METAL
#	define HF  min16float
#	define HF2 min16float2
#	define HF3 min16float3
#	define HF4 min16float4
#elif BGFX_SHADER_LANGUAGE_GLSL
#	define HF  mediump float
#	define HF2 mediump vec2
#	define HF3 mediump vec3
#	define HF4 mediump vec4
#else
#	define HF  float
#	define HF2 vec2
#	define HF3 vec3
#	define HF4 vec4
#endif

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

HF fast_lanczos2(HF x)
{
	HF wA = x - 4.0;
	HF wB = x * wA - wA;
	wA *= wA;
	return wB * wA;
}

HF2 weight_y(HF dx, HF dy, HF c, HF stdv)
{
	HF x = ((dx * dx) + (dy * dy)) * 0.55 + clamp(abs(c) * stdv, 0.0, 1.0);
	HF w = fast_lanczos2(x);
	HF2 r;
	r.x = w;
	r.y = w * c;
	return r;
}

void main()
{
	vec2 sp = source_pos(v_texcoord0);   // = uv * src - 0.5 of Qualcomm's shader
	HF3 rgb = texture2DLod(s_color, (sp + vec2_splat(0.5)) * SRC_RCP, 0.0).rgb;   // bilinear (the host binds a linear sampler)

	vec2 imgCoord = sp + vec2(0.0, 1.0);   // uv * size + (-0.5, 0.5)
	vec2 imgCoordPixel = floor(imgCoord);
	HF2 pl = imgCoord - imgCoordPixel;
	HF4 left = gather_green(imgCoordPixel);

	HF edgeVote = abs(left.z - left.y) + abs(rgb.g - left.y) + abs(rgb.g - left.z);
	if (edgeVote > SGSR_EDGE_THRESHOLD)
	{
		vec2 c = imgCoordPixel + vec2(1.0, 0.0);
		HF4 right = gather_green(c + vec2(1.0, 0.0));
		HF4 upDown;
		upDown.xy = gather_green(c + vec2(0.0, -1.0)).wz;
		upDown.zw = gather_green(c + vec2(0.0, 1.0)).yx;

		HF mean = (left.y + left.z + right.x + right.w) * 0.25;
		left = left - mean;
		right = right - mean;
		upDown = upDown - mean;
		HF centre = rgb.g - mean;

		HF sum = (abs(left.x) + abs(left.y) + abs(left.z) + abs(left.w)) + (abs(right.x) + abs(right.y) + abs(right.z) + abs(right.w))
		       + (abs(upDown.x) + abs(upDown.y) + abs(upDown.z) + abs(upDown.w));
		HF stdv = 2.181818 / sum;

		HF2 aWY = weight_y(pl.x, pl.y + 1.0, upDown.x, stdv);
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

		HF finalY = aWY.y / aWY.x;
		HF max4 = max(max(left.y, left.z), max(right.x, right.w));
		HF min4 = min(min(left.y, left.z), min(right.x, right.w));
		finalY = clamp(SHARP * finalY, min4, max4);

		HF deltaY = finalY - centre;
		deltaY = clamp(deltaY, -23.0 / 255.0, 23.0 / 255.0);   // smooth high contrast input
		rgb = clamp(rgb + deltaY, 0.0, 1.0);
	}
	gl_FragColor = vec4(rgb, 1.0);
}
