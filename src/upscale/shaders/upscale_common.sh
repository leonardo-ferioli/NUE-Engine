// Shared by the spatial upscaler fragment shaders (src/upscale, docs/UPSCALING.md). The math of every shader is the one of src/upscale/reference.h.
//   s_color      the source image, clamp to edge; point or bilinear filter chosen by the host (spatial_bgfx.cpp)
//   u_params[0]  source size in texels: (w, h, 1/w, 1/h)
//   u_params[1]  destination size in pixels: (w, h, 1/w, 1/h)
//   u_params[2]  x = sharpness (CAS: 0..1) or strength (RCAS: 2^-stops); y = the clamp of the result (1 for SDR, 65504 for HDR)
#include <bgfx_shader.sh>

SAMPLER2D(s_color, 0);
uniform vec4 u_params[3];

#define SRC_SIZE (u_params[0].xy)
#define SRC_RCP  (u_params[0].zw)
#define DST_SIZE (u_params[1].xy)
#define SHARP    (u_params[2].x)
#define MAXV     (u_params[2].y)

// The texel at integer position `p` (its centre: with a bilinear sampler this is still the texel itself). Outside the image the sampler clamps.
vec3 fetch_texel(vec2 p)
{
	return texture2DLod(s_color, (p + vec2_splat(0.5)) * SRC_RCP, 0.0).rgb;
}

// Source position of this fragment in texels (texel centres at integers): (x + 0.5) * src / dst - 0.5.
vec2 source_pos(vec2 uv)
{
	return uv * SRC_SIZE - vec2_splat(0.5);
}

// FidelityFX luma (FSR 1): 0.5 * R + G + 0.5 * B.
float luma_of(vec3 c)
{
	return c.b * 0.5 + (c.r * 0.5 + c.g);
}
