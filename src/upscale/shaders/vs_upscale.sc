$input a_position, a_texcoord0
$output v_texcoord0

#include <bgfx_shader.sh>

// A screen-covering triangle in clip space; the texture coordinates already follow the renderer's origin convention (see src/upscale/spatial_bgfx.cpp).
void main()
{
	gl_Position = vec4(a_position.xy, 0.0, 1.0);
	v_texcoord0 = a_texcoord0;
}
