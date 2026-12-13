$input v_texcoord0

// NVIDIA Image Scaling (NIS) v1.0.3, NVScaler path, SDR, ported from NIS/NIS_Scaler.h to a per-pixel bgfx fragment shader for NUE: the compute version
// shares a luma tile and an edge map between the threads of a block; here every fragment reads its own 6x6 luma window and computes the four edge
// maps it interpolates. Same math, more texture reads. reference.h: nis_pixel().
//   s_color    the source, bilinear clamped sampler (texel centres give the texel itself; the final chroma tap is bilinear as in NIS)
//   s_coef     4x64 RGBA32F, point sampler: per phase row, texel 0 = coef_scale[0..3], 1 = coef_scale[4..5], 2 = coef_usm[0..3], 3 = coef_usm[4..5]
//   u_nis[0]   kDetectRatio, kDetectThres, kMinContrastRatio, kRatioNorm
//   u_nis[1]   kContrastBoost, kEps, kSharpStartY, kSharpScaleY
//   u_nis[2]   kSharpStrengthMin, kSharpStrengthScale, kSharpLimitMin, kSharpLimitScale
//
// The MIT License(MIT)
//
// Copyright(c) 2022 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
//
// Permission is hereby granted, free of charge, to any person obtaining a copy of
// this software and associated documentation files(the "Software"), to deal in
// the Software without restriction, including without limitation the rights to
// use, copy, modify, merge, publish, distribute, sublicense, and / or sell copies of
// the Software, and to permit persons to whom the Software is furnished to do so,
// subject to the following conditions :
//
// The above copyright notice and this permission notice shall be included in all
// copies or substantial portions of the Software.
//
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS
// FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.IN NO EVENT SHALL THE AUTHORS OR
// COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER
// IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN
// CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.

#include "upscale_common.sh"

SAMPLER2D(s_coef, 1);
uniform vec4 u_nis[3];

#define kDetectRatio        (u_nis[0].x)
#define kDetectThres        (u_nis[0].y)
#define kMinContrastRatio   (u_nis[0].z)
#define kRatioNorm          (u_nis[0].w)
#define kContrastBoost      (u_nis[1].x)
#define kEps                (u_nis[1].y)
#define kSharpStartY        (u_nis[1].z)
#define kSharpScaleY        (u_nis[1].w)
#define kSharpStrengthMin   (u_nis[2].x)
#define kSharpStrengthScale (u_nis[2].y)
#define kSharpLimitMin      (u_nis[2].z)
#define kSharpLimitScale    (u_nis[2].w)

#define kPhaseCount 64

float nis_luma(vec3 c)
{
	return 0.2126 * c.r + 0.7152 * c.g + 0.0722 * c.b;
}

vec4 coef4(float column, int phase)
{
	return texture2DLod(s_coef, vec2((column + 0.5) * 0.25, (float(phase) + 0.5) * (1.0 / 64.0)), 0.0);
}

// Edge weights (0, 90, 45, 135 degrees) of a 3x3 luma window (row-major).
vec4 get_edge_map(float p00, float p01, float p02, float p10, float p11, float p12, float p20, float p21, float p22)
{
	float g_0   = abs(p00 + p01 + p02 - p20 - p21 - p22);
	float g_45  = abs(p10 + p00 + p01 - p21 - p22 - p12);
	float g_90  = abs(p00 + p10 + p20 - p02 - p12 - p22);
	float g_135 = abs(p10 + p20 + p21 - p01 - p02 - p12);

	float g_0_90_max   = max(g_0, g_90);
	float g_0_90_min   = min(g_0, g_90);
	float g_45_135_max = max(g_45, g_135);
	float g_45_135_min = min(g_45, g_135);

	if (g_0_90_max + g_45_135_max == 0.0)
	{
		return vec4_splat(0.0);
	}

	float e_0_90   = min(g_0_90_max / (g_0_90_max + g_45_135_max), 1.0);
	float e_45_135 = 1.0 - e_0_90;

	bool c_0_90   = (g_0_90_max > (g_0_90_min * kDetectRatio)) && (g_0_90_max > kDetectThres) && (g_0_90_max > g_45_135_min);
	bool c_45_135 = (g_45_135_max > (g_45_135_min * kDetectRatio)) && (g_45_135_max > kDetectThres) && (g_45_135_max > g_0_90_min);
	bool c_g_0_90   = g_0_90_max == g_0;
	bool c_g_45_135 = g_45_135_max == g_45;

	float f_e_0_90   = (c_0_90 && c_45_135) ? e_0_90 : 1.0;
	float f_e_45_135 = (c_0_90 && c_45_135) ? e_45_135 : 1.0;

	float weight_0   = (c_0_90 && c_g_0_90) ? f_e_0_90 : 0.0;
	float weight_90  = (c_0_90 && !c_g_0_90) ? f_e_0_90 : 0.0;
	float weight_45  = (c_45_135 && c_g_45_135) ? f_e_45_135 : 0.0;
	float weight_135 = (c_45_135 && !c_g_45_135) ? f_e_45_135 : 0.0;
	return vec4(weight_0, weight_90, weight_45, weight_135);
}

float calc_lti(float p0, float p1, float p2, float p3, float p4, float p5, int phase_index)
{
	bool selector = (phase_index <= kPhaseCount / 2);
	float sel = selector ? p0 : p3;
	float a_min = min(min(p1, p2), sel);
	float a_max = max(max(p1, p2), sel);
	sel = selector ? p2 : p5;
	float b_min = min(min(p3, p4), sel);
	float b_max = max(max(p3, p4), sel);
	float a_cont = a_max - a_min;
	float b_cont = b_max - b_min;
	float cont_ratio = max(a_cont, b_cont) / (min(a_cont, b_cont) + kEps);
	return (1.0 - clamp((cont_ratio - kMinContrastRatio) * kRatioNorm, 0.0, 1.0)) * kContrastBoost;
}

float eval_poly6(float p0, float p1, float p2, float p3, float p4, float p5, int phase)
{
	vec4 s0 = coef4(0.0, phase);
	vec4 s1 = coef4(1.0, phase);
	vec4 u0 = coef4(2.0, phase);
	vec4 u1 = coef4(3.0, phase);
	float y     = s0.x * p0 + s0.y * p1 + s0.z * p2 + s0.w * p3 + s1.x * p4 + s1.y * p5;
	float y_usm = u0.x * p0 + u0.y * p1 + u0.z * p2 + u0.w * p3 + u1.x * p4 + u1.y * p5;

	// a piece-wise ramp based on luma: sharpen as a function of luma, and limit the unsharp mask as a function of luma
	float y_scale = 1.0 - clamp((y - kSharpStartY) * kSharpScaleY, 0.0, 1.0);
	float y_sharpness = y_scale * kSharpStrengthScale + kSharpStrengthMin;
	y_usm *= y_sharpness;
	float y_sharpness_limit = (y_scale * kSharpLimitScale + kSharpLimitMin) * y;
	y_usm = min(y_sharpness_limit, max(-y_sharpness_limit, y_usm));
	// reduce ringing
	y_usm *= calc_lti(p0, p1, p2, p3, p4, p5, phase);
	return y + y_usm;
}

#define P(r, c) p[(r) * 6 + (c)]

void main()
{
	vec2 sp = source_pos(v_texcoord0);
	vec2 fl = floor(sp);
	vec2 fr = sp - fl;
	float fx = fr.x;
	float fy = fr.y;

	// 6x6 luma window, P(2, 2) is the texel at floor(sp)
	float p[36];
	for (int i = 0; i < 6; ++i)
	{
		for (int j = 0; j < 6; ++j)
		{
			p[i * 6 + j] = nis_luma(fetch_texel(fl + vec2(float(j - 2), float(i - 2))));
		}
	}

	// edge maps of the four texels around the sample, interpolated at the sub-texel position
	vec4 e00 = get_edge_map(P(1, 1), P(1, 2), P(1, 3), P(2, 1), P(2, 2), P(2, 3), P(3, 1), P(3, 2), P(3, 3));
	vec4 e01 = get_edge_map(P(1, 2), P(1, 3), P(1, 4), P(2, 2), P(2, 3), P(2, 4), P(3, 2), P(3, 3), P(3, 4));
	vec4 e10 = get_edge_map(P(2, 1), P(2, 2), P(2, 3), P(3, 1), P(3, 2), P(3, 3), P(4, 1), P(4, 2), P(4, 3));
	vec4 e11 = get_edge_map(P(2, 2), P(2, 3), P(2, 4), P(3, 2), P(3, 3), P(3, 4), P(4, 2), P(4, 3), P(4, 4));
	vec4 w = mix(mix(e00, e01, fx), mix(e10, e11, fx), fy);

	int fx_int = int(fx * float(kPhaseCount));
	int fy_int = int(fy * float(kPhaseCount));

	// traditional 6x6 scaler (FilterNormal)
	vec4 cy0 = coef4(0.0, fy_int);
	vec4 cy1 = coef4(1.0, fy_int);
	vec4 cx0 = coef4(0.0, fx_int);
	vec4 cx1 = coef4(1.0, fx_int);
	float cy[6];
	cy[0] = cy0.x; cy[1] = cy0.y; cy[2] = cy0.z; cy[3] = cy0.w; cy[4] = cy1.x; cy[5] = cy1.y;
	float cx[6];
	cx[0] = cx0.x; cx[1] = cx0.y; cx[2] = cx0.z; cx[3] = cx0.w; cx[4] = cx1.x; cx[5] = cx1.y;
	float h_acc = 0.0;
	for (int jj = 0; jj < 6; ++jj)
	{
		float v_acc = 0.0;
		for (int ii = 0; ii < 6; ++ii)
		{
			v_acc += p[ii * 6 + jj] * cy[ii];
		}
		h_acc += v_acc * cx[jj];
	}
	float baseWeight = 1.0 - w.x - w.y - w.z - w.w;
	float opY = h_acc * baseWeight;

	// directional filter bank (AddDirFilters)
	if (w.x > 0.0)
	{
		// 0 deg
		opY += eval_poly6(mix(P(0, 2), P(0, 3), fx), mix(P(1, 2), P(1, 3), fx), mix(P(2, 2), P(2, 3), fx),
		                  mix(P(3, 2), P(3, 3), fx), mix(P(4, 2), P(4, 3), fx), mix(P(5, 2), P(5, 3), fx), fy_int) * w.x;
	}
	if (w.y > 0.0)
	{
		// 90 deg
		opY += eval_poly6(mix(P(2, 0), P(3, 0), fy), mix(P(2, 1), P(3, 1), fy), mix(P(2, 2), P(3, 2), fy),
		                  mix(P(2, 3), P(3, 3), fy), mix(P(2, 4), P(3, 4), fy), mix(P(2, 5), P(3, 5), fy), fx_int) * w.y;
	}
	if (w.z > 0.0)
	{
		// 45 deg
		float b45 = 0.5 + 0.5 * (fx - fy);
		float t[7];
		t[1] = mix(P(2, 1), P(1, 2), b45);
		t[3] = mix(P(3, 2), P(2, 3), b45);
		t[5] = mix(P(4, 3), P(3, 4), b45);
		b45 = b45 - 0.5;
		bool pos = b45 >= 0.0;
		float a = pos ? P(0, 2) : P(2, 0);
		float b = pos ? P(1, 3) : P(3, 1);
		float c = pos ? P(2, 4) : P(4, 2);
		float d = pos ? P(3, 5) : P(5, 3);
		t[0] = mix(P(1, 1), a, abs(b45));
		t[2] = mix(P(2, 2), b, abs(b45));
		t[4] = mix(P(3, 3), c, abs(b45));
		t[6] = mix(P(4, 4), d, abs(b45));
		float p45 = fx + fy;
		int o = 0;
		if (p45 >= 1.0)
		{
			o = 1;
			p45 = p45 - 1.0;
		}
		opY += eval_poly6(t[o], t[o + 1], t[o + 2], t[o + 3], t[o + 4], t[o + 5], int(p45 * float(kPhaseCount))) * w.z;
	}
	if (w.w > 0.0)
	{
		// 135 deg
		float b135 = 0.5 * (fx + fy);
		float t[7];
		t[1] = mix(P(3, 1), P(4, 2), b135);
		t[3] = mix(P(2, 2), P(3, 3), b135);
		t[5] = mix(P(1, 3), P(2, 4), b135);
		b135 = b135 - 0.5;
		bool pos = b135 >= 0.0;
		float a = pos ? P(5, 2) : P(3, 0);
		float b = pos ? P(4, 3) : P(2, 1);
		float c = pos ? P(3, 4) : P(1, 2);
		float d = pos ? P(2, 5) : P(0, 3);
		t[0] = mix(P(4, 1), a, abs(b135));
		t[2] = mix(P(3, 2), b, abs(b135));
		t[4] = mix(P(2, 3), c, abs(b135));
		t[6] = mix(P(1, 4), d, abs(b135));
		float p135 = 1.0 + (fx - fy);
		int o = 0;
		if (p135 >= 1.0)
		{
			o = 1;
			p135 = p135 - 1.0;
		}
		opY += eval_poly6(t[o], t[o + 1], t[o + 2], t[o + 3], t[o + 4], t[o + 5], int(p135 * float(kPhaseCount))) * w.w;
	}

	// bilinear tap for the colour, then move its luma to the filtered one
	vec3 op = texture2DLod(s_color, (sp + vec2_splat(0.5)) * SRC_RCP, 0.0).rgb;
	float corr = opY - nis_luma(op);
	gl_FragColor = vec4(clamp(op + vec3_splat(corr), 0.0, 1.0), 1.0);
}
