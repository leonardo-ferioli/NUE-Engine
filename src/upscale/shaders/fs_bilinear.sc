$input v_texcoord0

#include "upscale_common.sh"

// The host binds a bilinear sampler: this is the hardware filter.
void main()
{
	gl_FragColor = vec4(texture2DLod(s_color, v_texcoord0, 0.0).rgb, 1.0);
}
