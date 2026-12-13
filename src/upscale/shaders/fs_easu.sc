$input v_texcoord0

// AMD FidelityFX Super Resolution 1.0, EASU (edge adaptive spatial upsampling), ported from ffx-fsr/ffx_fsr1.h (FsrEasuF) to bgfx shader language for
// NUE: 12 point taps around the output pixel, the edge direction and its length from the luma gradients of the four bilinear quads, a Lanczos-like
// kernel stretched along the edge, deringing clamp. Full precision (exact reciprocals instead of the FidelityFX approximations). reference.h: easu_pixel().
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

// Accumulates the direction and length estimate of one bilinear quad (luma of the 5 taps around it: a above, b left, c centre, d right, e below).
void easu_set(inout vec2 dir, inout float len, vec2 pp, bool biS, bool biT, bool biU, bool biV,
              float lA, float lB, float lC, float lD, float lE)
{
	float w = 0.0;
	if (biS) w = (1.0 - pp.x) * (1.0 - pp.y);
	if (biT) w = pp.x * (1.0 - pp.y);
	if (biU) w = (1.0 - pp.x) * pp.y;
	if (biV) w = pp.x * pp.y;

	float dc = lD - lC;
	float cb = lC - lB;
	float lenX = 1.0 / max(max(abs(dc), abs(cb)), 1e-6);
	float dirX = lD - lB;
	dir.x += dirX * w;
	lenX = clamp(abs(dirX) * lenX, 0.0, 1.0);
	lenX *= lenX;
	len += lenX * w;

	float ec = lE - lC;
	float ca = lC - lA;
	float lenY = 1.0 / max(max(abs(ec), abs(ca)), 1e-6);
	float dirY = lE - lA;
	dir.y += dirY * w;
	lenY = clamp(abs(dirY) * lenY, 0.0, 1.0);
	lenY *= lenY;
	len += lenY * w;
}

void easu_tap(inout vec3 aC, inout float aW, vec2 off, vec2 dir, vec2 len, float lob, float clp, vec3 c)
{
	vec2 v;
	v.x = off.x * dir.x + off.y * dir.y;
	v.y = off.x * (-dir.y) + off.y * dir.x;
	v *= len;
	float d2 = min(v.x * v.x + v.y * v.y, clp);
	float wB = 2.0 / 5.0 * d2 - 1.0;
	float wA = lob * d2 - 1.0;
	wB *= wB;
	wA *= wA;
	wB = 25.0 / 16.0 * wB - (25.0 / 16.0 - 1.0);
	float w = wB * wA;
	aC += c * w;
	aW += w;
}

void main()
{
	// Source position of this output pixel; fp is the integer texel f of the pattern, pp the sub-texel offset.
	vec2 pp = v_texcoord0 * SRC_SIZE - vec2_splat(0.5);
	vec2 fp = floor(pp);
	pp -= fp;

	//    b c
	//  e f g h
	//  i j k l
	//    n o
	vec3 bC = fetch_texel(fp + vec2( 0.0, -1.0));
	vec3 cC = fetch_texel(fp + vec2( 1.0, -1.0));
	vec3 eC = fetch_texel(fp + vec2(-1.0,  0.0));
	vec3 fC = fetch_texel(fp + vec2( 0.0,  0.0));
	vec3 gC = fetch_texel(fp + vec2( 1.0,  0.0));
	vec3 hC = fetch_texel(fp + vec2( 2.0,  0.0));
	vec3 iC = fetch_texel(fp + vec2(-1.0,  1.0));
	vec3 jC = fetch_texel(fp + vec2( 0.0,  1.0));
	vec3 kC = fetch_texel(fp + vec2( 1.0,  1.0));
	vec3 lC = fetch_texel(fp + vec2( 2.0,  1.0));
	vec3 nC = fetch_texel(fp + vec2( 0.0,  2.0));
	vec3 oC = fetch_texel(fp + vec2( 1.0,  2.0));

	float bL = luma_of(bC), cL = luma_of(cC), eL = luma_of(eC), fL = luma_of(fC), gL = luma_of(gC), hL = luma_of(hC);
	float iL = luma_of(iC), jL = luma_of(jC), kL = luma_of(kC), lL = luma_of(lC), nL = luma_of(nC), oL = luma_of(oC);

	vec2 dir = vec2(0.0, 0.0);
	float len = 0.0;
	easu_set(dir, len, pp, true,  false, false, false, bL, eL, fL, gL, jL);
	easu_set(dir, len, pp, false, true,  false, false, cL, fL, gL, hL, kL);
	easu_set(dir, len, pp, false, false, true,  false, fL, iL, jL, kL, nL);
	easu_set(dir, len, pp, false, false, false, true,  gL, jL, kL, lL, oL);

	// Normalise the direction (flat areas get an arbitrary one, the kernel is then isotropic through len = 0).
	vec2 dir2 = dir * dir;
	float dirR = dir2.x + dir2.y;
	bool zro = dirR < (1.0 / 32768.0);
	dirR = 1.0 / sqrt(max(dirR, 1e-9));
	dirR = zro ? 1.0 : dirR;
	dir.x = zro ? 1.0 : dir.x;
	dir *= vec2_splat(dirR);

	len = len * 0.5;
	len *= len;
	float stretch = (dir.x * dir.x + dir.y * dir.y) / max(max(abs(dir.x), abs(dir.y)), 1e-6);
	vec2 len2 = vec2(1.0 + (stretch - 1.0) * len, 1.0 - 0.5 * len);
	float lob = 0.5 + ((1.0 / 4.0 - 0.04) - 0.5) * len;
	float clp = 1.0 / lob;

	vec3 aC = vec3_splat(0.0);
	float aW = 0.0;
	easu_tap(aC, aW, vec2( 0.0, -1.0) - pp, dir, len2, lob, clp, bC);
	easu_tap(aC, aW, vec2( 1.0, -1.0) - pp, dir, len2, lob, clp, cC);
	easu_tap(aC, aW, vec2(-1.0,  1.0) - pp, dir, len2, lob, clp, iC);
	easu_tap(aC, aW, vec2( 0.0,  1.0) - pp, dir, len2, lob, clp, jC);
	easu_tap(aC, aW, vec2( 0.0,  0.0) - pp, dir, len2, lob, clp, fC);
	easu_tap(aC, aW, vec2(-1.0,  0.0) - pp, dir, len2, lob, clp, eC);
	easu_tap(aC, aW, vec2( 1.0,  1.0) - pp, dir, len2, lob, clp, kC);
	easu_tap(aC, aW, vec2( 2.0,  1.0) - pp, dir, len2, lob, clp, lC);
	easu_tap(aC, aW, vec2( 2.0,  0.0) - pp, dir, len2, lob, clp, hC);
	easu_tap(aC, aW, vec2( 1.0,  0.0) - pp, dir, len2, lob, clp, gC);
	easu_tap(aC, aW, vec2( 1.0,  2.0) - pp, dir, len2, lob, clp, oC);
	easu_tap(aC, aW, vec2( 0.0,  2.0) - pp, dir, len2, lob, clp, nC);

	// The result cannot leave the range of the four centre taps: no ringing.
	vec3 min4 = min(min(fC, gC), min(jC, kC));
	vec3 max4 = max(max(fC, gC), max(jC, kC));
	vec3 pix = min(max4, max(min4, aC / aW));
	gl_FragColor = vec4(pix, 1.0);
}
