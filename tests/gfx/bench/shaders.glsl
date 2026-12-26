// The shaders of the draw cost benchmark for Vulkan: "//@ name.stage" starts each. nue/tests/d3d/make_shaders.py of nue-bgfx, with --in and this folder, writes shaders.h. The same in HLSL: scene.cpp.
//@ bench.vert
#version 450
layout(set = 0, binding = 0) uniform B { vec4 c[16]; } b;
layout(location = 0) in vec3 position;
layout(location = 1) in vec4 uv;
layout(location = 0) out vec4 o;
void main() { o = uv + b.c[4]; gl_Position = vec4(position.xy * b.c[0].xy + b.c[0].zw, position.z + b.c[1].z, 1.0); }

//@ bench.frag
#version 450
layout(set = 0, binding = 1) uniform B { vec4 c[16]; } b;
layout(set = 0, binding = 2) uniform texture2D t0;
layout(set = 0, binding = 3) uniform texture2D t1;
layout(set = 0, binding = 4) uniform texture2D t2;
layout(set = 0, binding = 5) uniform texture2D t3;
layout(set = 0, binding = 18) uniform sampler s0;
layout(set = 0, binding = 19) uniform sampler s1;
layout(set = 0, binding = 20) uniform sampler s2;
layout(set = 0, binding = 21) uniform sampler s3;
layout(location = 0) in vec4 uv;
layout(location = 0) out vec4 o;
void main() { o = texture(sampler2D(t0, s0), uv.xy) * b.c[0] + texture(sampler2D(t1, s1), uv.xy) * b.c[1] + texture(sampler2D(t2, s2), uv.xy) * b.c[2] + texture(sampler2D(t3, s3), uv.xy) * b.c[3]; }
