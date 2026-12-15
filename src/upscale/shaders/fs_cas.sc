$input v_texcoord0

// AMD FidelityFX Contrast Adaptive Sharpening (CAS), no-scaling path, ported from ffx-cas/ffx_cas.h to bgfx shader language for NUE (full precision; the
// reciprocal and square-root approximations of FidelityFX are replaced by exact operations). Source size == destination size. reference.h: cas().
//
// Copyright (c) 2017-2019 Advanced Micro Devices, Inc. All rights reserved.
// Copyright (c) 2020 Advanced Micro Devices, Inc. All rights reserved.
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

void main()
{
	vec2 p = floor(v_texcoord0 * SRC_SIZE);
	//  a b c
	//  d e f
	//  g h i
	vec3 a = fetch_texel(p + vec2(-1.0, -1.0));
	vec3 b = fetch_texel(p + vec2( 0.0, -1.0));
	vec3 c = fetch_texel(p + vec2( 1.0, -1.0));
	vec3 d = fetch_texel(p + vec2(-1.0,  0.0));
	vec3 e = fetch_texel(p);
	vec3 f = fetch_texel(p + vec2( 1.0,  0.0));
	vec3 g = fetch_texel(p + vec2(-1.0,  1.0));
	vec3 h = fetch_texel(p + vec2( 0.0,  1.0));
	vec3 i = fetch_texel(p + vec2( 1.0,  1.0));

	// Soft min and max: the cross plus the full 3x3.
	vec3 mn  = min(min(min(d, e), min(f, b)), h);
	vec3 mn2 = min(min(min(mn, a), min(c, g)), i);
	mn = mn + mn2;
	vec3 mx  = max(max(max(d, e), max(f, b)), h);
	vec3 mx2 = max(max(max(mx, a), max(c, g)), i);
	mx = mx + mx2;

	// Smooth minimum distance to the signal limit divided by the smooth maximum.
	vec3 amp = clamp(min(mn, vec3_splat(2.0) - mx) / max(mx, vec3_splat(1e-4)), 0.0, 1.0);
	amp = sqrt(amp);
	float peak = -1.0 / mix(8.0, 5.0, clamp(SHARP, 0.0, 1.0));
	vec3 w = amp * peak;
	vec3 rcpw = vec3_splat(1.0) / (vec3_splat(1.0) + 4.0 * w);
	gl_FragColor = vec4(clamp((b * w + d * w + f * w + h * w + e) * rcpw, 0.0, 1.0), 1.0);
}
