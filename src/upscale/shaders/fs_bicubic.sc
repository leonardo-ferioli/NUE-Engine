$input v_texcoord0

#include "upscale_common.sh"

// Catmull-Rom (B = 0, C = 0.5) as nine bilinear taps (the 4x4 kernel folded: the two middle weights share one tap per axis). The host binds a bilinear,
// clamped sampler. reference.h: bicubic().
void main()
{
	vec2 samplePos = v_texcoord0 * SRC_SIZE;
	vec2 texPos1   = floor(samplePos - vec2_splat(0.5)) + vec2_splat(0.5);
	vec2 f         = samplePos - texPos1;

	vec2 w0  = f * (vec2_splat(-0.5) + f * (vec2_splat(1.0) - 0.5 * f));
	vec2 w1  = vec2_splat(1.0) + f * f * (vec2_splat(-2.5) + 1.5 * f);
	vec2 w2  = f * (vec2_splat(0.5) + f * (vec2_splat(2.0) - 1.5 * f));
	vec2 w3  = f * f * (vec2_splat(-0.5) + 0.5 * f);
	vec2 w12 = w1 + w2;
	vec2 offset12 = w2 / w12;

	vec2 t0  = (texPos1 - vec2_splat(1.0)) * SRC_RCP;
	vec2 t3  = (texPos1 + vec2_splat(2.0)) * SRC_RCP;
	vec2 t12 = (texPos1 + offset12) * SRC_RCP;

	vec3 c = vec3_splat(0.0);
	c += texture2DLod(s_color, vec2(t0.x,  t0.y),  0.0).rgb * (w0.x  * w0.y);
	c += texture2DLod(s_color, vec2(t12.x, t0.y),  0.0).rgb * (w12.x * w0.y);
	c += texture2DLod(s_color, vec2(t3.x,  t0.y),  0.0).rgb * (w3.x  * w0.y);
	c += texture2DLod(s_color, vec2(t0.x,  t12.y), 0.0).rgb * (w0.x  * w12.y);
	c += texture2DLod(s_color, vec2(t12.x, t12.y), 0.0).rgb * (w12.x * w12.y);
	c += texture2DLod(s_color, vec2(t3.x,  t12.y), 0.0).rgb * (w3.x  * w12.y);
	c += texture2DLod(s_color, vec2(t0.x,  t3.y),  0.0).rgb * (w0.x  * w3.y);
	c += texture2DLod(s_color, vec2(t12.x, t3.y),  0.0).rgb * (w12.x * w3.y);
	c += texture2DLod(s_color, vec2(t3.x,  t3.y),  0.0).rgb * (w3.x  * w3.y);

	gl_FragColor = vec4(clamp(c, 0.0, MAXV), 1.0);
}
