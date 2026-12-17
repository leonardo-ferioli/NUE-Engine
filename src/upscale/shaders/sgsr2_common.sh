// Shared by the SGSR 2 fragment passes (fs_sgsr2_convert.sc, fs_sgsr2_upscale.sc; host: src/upscale/sgsr2.cpp). Qualcomm's uniform block as bgfx vec4s:
//   u_sgsr2[0]  renderSize.xy, renderSizeRcp.xy
//   u_sgsr2[1]  outputSize.xy, outputSizeRcp.xy
//   u_sgsr2[2]  jitterOffset.xy (render pixels, the colour at pixel i shows the scene at i + 0.5 - jitter), scaleRatio.xy
//   u_sgsr2[3]  cameraFovAngleHor (tan(fov_y / 2) * aspect), minLerpContribution, reset (0 / 1), inverted depth (0 / 1)
//   u_sgsr2[4]  xy: render pixels -> Qualcomm's clip-space motion (2 / renderSize): NUE's motion vectors are current minus previous position in render pixels
#include <bgfx_shader.sh>

uniform vec4 u_sgsr2[5];

#define RENDER_SIZE     (u_sgsr2[0].xy)
#define RENDER_RCP      (u_sgsr2[0].zw)
#define OUTPUT_SIZE     (u_sgsr2[1].xy)
#define OUTPUT_RCP      (u_sgsr2[1].zw)
#define JITTER          (u_sgsr2[2].xy)
#define SCALE_RATIO     (u_sgsr2[2].zw)
#define FOV_HOR         (u_sgsr2[3].x)
#define MIN_LERP        (u_sgsr2[3].y)
#define RESET           (u_sgsr2[3].z)
#define INVERTED_DEPTH  (u_sgsr2[3].w)
#define MOTION_TO_CLIP  (u_sgsr2[4].xy)

// texelFetch with the coordinate clamped to the image (Qualcomm's gathers use a clamp-to-edge sampler; an out-of-range Load returns 0 on Direct3D).
ivec2 clamp_texel(vec2 p, vec2 size)
{
	return ivec2(clamp(p, vec2_splat(0.0), size - vec2_splat(1.0)));
}
