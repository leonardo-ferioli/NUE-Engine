$input v_texcoord0

// Motion vectors for Adreno Neural Fusion (src/upscale/anf/anf.cpp): NUE's motion vectors (render pixels, current minus previous position, s_color, point
// sampled) as ANF's UV displacement (0.5 * (current NDC - previous NDC) = current UV - previous UV, INTEGRATION-GUIDE.md "Motion vectors"). Drawn at the render
// size: SRC_SIZE is the render size, SRC_RCP its reciprocal.
#include "upscale_common.sh"

void main()
{
	vec2 p = floor(v_texcoord0 * SRC_SIZE);
	vec2 mv = texture2DLod(s_color, (p + vec2_splat(0.5)) * SRC_RCP, 0.0).xy;
	gl_FragColor = vec4(mv * SRC_RCP, 0.0, 1.0);
}
