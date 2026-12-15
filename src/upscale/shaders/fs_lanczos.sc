$input v_texcoord0

#include "upscale_common.sh"

// Lanczos-3, 6x6 taps with point sampling, weights renormalised so the filter never changes the brightness at an edge of the image. reference.h: lanczos().
float lanczos3(float x)
{
	float ax = abs(x);
	if (ax < 1e-5) return 1.0;
	if (ax >= 3.0) return 0.0;
	float px = 3.14159265 * ax;
	return 3.0 * sin(px) * sin(px / 3.0) / (px * px);
}

void main()
{
	vec2 pp   = source_pos(v_texcoord0);
	vec2 base = floor(pp);
	vec2 fr   = pp - base;

	vec3 acc = vec3_splat(0.0);
	float wsum = 0.0;
	for (int j = -2; j <= 3; ++j)
	{
		float wy = lanczos3(float(j) - fr.y);
		for (int i = -2; i <= 3; ++i)
		{
			float w = lanczos3(float(i) - fr.x) * wy;
			acc += fetch_texel(base + vec2(float(i), float(j))) * w;
			wsum += w;
		}
	}
	gl_FragColor = vec4(clamp(acc / wsum, 0.0, MAXV), 1.0);
}
