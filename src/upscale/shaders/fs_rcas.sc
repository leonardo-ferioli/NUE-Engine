$input v_texcoord0

// AMD FidelityFX Super Resolution 1.0, RCAS (robust contrast adaptive sharpening) of the EASU result, ported from ffx-fsr/ffx_fsr1.h (FsrRcasF) to bgfx
// shader language for NUE, full precision. SHARP = strength = 2^-stops (0 stops = sharpest). Source size == destination size. reference.h: rcas_pixel().
//
// Copyright (c) 2021 Advanced Micro Devices, Inc. All rights reserved.
//
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:
//
// The above copyright notice and this permission notice shall be included in
// all copies or substantial portions of the Software.
//
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.  IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
// THE SOFTWARE.

#include "upscale_common.sh"

#define FSR_RCAS_LIMIT (0.25 - (1.0 / 16.0))

void main()
{
	//    b
	//  d e f
	//    h
	vec2 p = floor(v_texcoord0 * SRC_SIZE);
	vec3 b = fetch_texel(p + vec2( 0.0, -1.0));
	vec3 d = fetch_texel(p + vec2(-1.0,  0.0));
	vec3 e = fetch_texel(p);
	vec3 f = fetch_texel(p + vec2( 1.0,  0.0));
	vec3 h = fetch_texel(p + vec2( 0.0,  1.0));

	float bL = luma_of(b), dL = luma_of(d), eL = luma_of(e), fL = luma_of(f), hL = luma_of(h);

	// Noise detection: fade the sharpening where the cross is noisy relative to its range.
	float nz = 0.25 * (bL + dL + fL + hL) - eL;
	float range = max(max(max(bL, dL), max(eL, fL)), hL) - min(min(min(bL, dL), min(eL, fL)), hL);
	nz = clamp(abs(nz) / max(range, 1e-5), 0.0, 1.0);
	nz = -0.5 * nz + 1.0;

	// The strongest negative lobe that neither clips below 0 nor above 1.
	vec3 mn4 = min(min(min(b, d), f), h);
	vec3 mx4 = max(max(max(b, d), f), h);
	vec3 hitMin = min(mn4, e) / (4.0 * max(mx4, vec3_splat(1e-5)));
	vec3 hitMax = (vec3_splat(1.0) - max(mx4, e)) / min(4.0 * mn4 - vec3_splat(4.0), vec3_splat(-1e-5));
	vec3 lobeRGB = max(-hitMin, hitMax);
	float lobe = max(-FSR_RCAS_LIMIT, min(max(max(lobeRGB.r, lobeRGB.g), lobeRGB.b), 0.0)) * SHARP;
	lobe *= nz;

	float rcpL = 1.0 / (4.0 * lobe + 1.0);
	vec3 pix = (b + d + h + f) * (lobe * rcpL) + e * rcpL;
	gl_FragColor = vec4(clamp(pix, 0.0, 1.0), 1.0);
}
