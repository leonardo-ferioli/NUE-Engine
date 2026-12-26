// The shaders of the nue::d3d tests, one after the other: "//@ name.stage" starts each. tools: python make_shaders.py (glslc of the Android NDK or the Vulkan SDK) writes shaders.h.
// The set numbers are of no matter to the renderer: some are odd here to show it.

//@ quad.vert
// A rectangle in clip space (y up), as two triangles that are clockwise on the screen.
#version 450
layout(set = 3, binding = 7) uniform B { vec4 rect; vec4 zw; } b;
layout(location = 0) out vec2 uv;
void main() {
    vec2 corner[6] = vec2[](vec2(0, 1), vec2(1, 1), vec2(0, 0), vec2(0, 0), vec2(1, 1), vec2(1, 0));
    vec2 c = corner[gl_VertexIndex % 6];
    uv = vec2(c.x, 1.0 - c.y);
    gl_Position = vec4(mix(b.rect.xy, b.rect.zw, c), b.zw.x, 1.0);
}

//@ slope.vert
// The rectangle again, with z rising from left to right.
#version 450
layout(set = 0, binding = 0) uniform B { vec4 rect; vec4 zw; } b;
void main() {
    vec2 corner[6] = vec2[](vec2(0, 1), vec2(1, 1), vec2(0, 0), vec2(0, 0), vec2(1, 1), vec2(1, 0));
    vec2 c = corner[gl_VertexIndex % 6];
    gl_Position = vec4(mix(b.rect.xy, b.rect.zw, c), mix(b.zw.x, b.zw.y, c.x), 1.0);
}

//@ color.frag
#version 450
layout(set = 0, binding = 0) uniform B { vec4 color; } b;
layout(location = 0) out vec4 o;
void main() { o = b.color; }

//@ color_u.frag
#version 450
layout(set = 0, binding = 0) uniform B { uvec4 color; } b;
layout(location = 0) out uvec4 o;
void main() { o = b.color; }

//@ colors8.frag
#version 450
layout(set = 0, binding = 0) uniform B { vec4 color[8]; } b;
layout(location = 0) out vec4 o[8];
void main() { for (int i = 0; i < 8; ++i) o[i] = b.color[i]; }

//@ dual.frag
#version 450
layout(set = 0, binding = 0) uniform B { vec4 a; vec4 b; } b;
layout(location = 0, index = 0) out vec4 o0;
layout(location = 0, index = 1) out vec4 o1;
void main() { o0 = b.a; o1 = b.b; }

//@ many.frag
// 40 textures, a typed buffer, a structured buffer: pixel x shows what is in resource x.
#version 450
#define T(n) layout(set = 1, binding = n) uniform texture2D t##n;
T(0) T(1) T(2) T(3) T(4) T(5) T(6) T(7) T(8) T(9) T(10) T(11) T(12) T(13) T(14) T(15) T(16) T(17) T(18) T(19)
T(20) T(21) T(22) T(23) T(24) T(25) T(26) T(27) T(28) T(29) T(30) T(31) T(32) T(33) T(34) T(35) T(36) T(37) T(38) T(39)
layout(set = 1, binding = 40) uniform textureBuffer typed;
layout(std430, set = 1, binding = 41) buffer S { vec4 v[]; } structured;
layout(location = 0) out vec4 o;
void main() {
    int x = int(gl_FragCoord.x);
    o = vec4(-1);
#define L(n) if (x == n) o = texelFetch(t##n, ivec2(0), 0);
    L(0) L(1) L(2) L(3) L(4) L(5) L(6) L(7) L(8) L(9) L(10) L(11) L(12) L(13) L(14) L(15) L(16) L(17) L(18) L(19)
    L(20) L(21) L(22) L(23) L(24) L(25) L(26) L(27) L(28) L(29) L(30) L(31) L(32) L(33) L(34) L(35) L(36) L(37) L(38) L(39)
    if (x == 40) o = texelFetch(typed, 2);
    if (x == 41) o = structured.v[3];
}

//@ samplers.frag
// One texture, 16 samplers: pixel x looks beside the texture with sampler x.
#version 450
#define S(n) layout(set = 0, binding = n) uniform sampler s##n;
S(0) S(1) S(2) S(3) S(4) S(5) S(6) S(7) S(8) S(9) S(10) S(11) S(12) S(13) S(14) S(15)
layout(set = 0, binding = 16) uniform texture2D t;
layout(location = 0) out vec4 o;
void main() {
    int x = int(gl_FragCoord.x);
    o = vec4(-1);
#define L(n) if (x == n) o = textureLod(sampler2D(t, s##n), vec2(1.25, 0.5), 0.0);
    L(0) L(1) L(2) L(3) L(4) L(5) L(6) L(7) L(8) L(9) L(10) L(11) L(12) L(13) L(14) L(15)
}

//@ constants.frag
// 14 constant buffers of 4096 vectors, all indexed with a number the compiler does not know.
#version 450
#define B(n) layout(set = 0, binding = n) uniform B##n { vec4 v[4096]; } b##n;
B(0) B(1) B(2) B(3) B(4) B(5) B(6) B(7) B(8) B(9) B(10) B(11) B(12) B(13)
layout(location = 0) out vec4 o;
void main() {
    int x = int(gl_FragCoord.x), i = int(gl_FragCoord.y) * 273;
    o = vec4(-1);
#define L(n) if (x == n) o = b##n.v[i];
    L(0) L(1) L(2) L(3) L(4) L(5) L(6) L(7) L(8) L(9) L(10) L(11) L(12) L(13)
}

//@ big.vert
// 32 KB of constants in a storage buffer block (BindingType::ConstantStorage): the rectangle is at its end. The block does not say readonly: the renderer does.
#version 450
layout(std430, set = 0, binding = 0) buffer B { vec4 v[2048]; } b;
layout(location = 0) flat out vec4 last;
void main() {
    vec2 corner[6] = vec2[](vec2(0, 1), vec2(1, 1), vec2(0, 0), vec2(0, 0), vec2(1, 1), vec2(1, 0));
    vec4 rect = b.v[2046];
    last = b.v[2047];
    gl_Position = vec4(mix(rect.xy, rect.zw, corner[gl_VertexIndex % 6]), 0.5, 1.0);
}

//@ big.frag
// 0: what the vertex shader read, 1 and 2: two such blocks, 3: a uniform block next to them.
#version 450
layout(std430, set = 0, binding = 0) readonly buffer B0 { vec4 v[2048]; } b0;
layout(std430, set = 0, binding = 1) readonly buffer B1 { vec4 v[2048]; } b1;
layout(set = 0, binding = 2) uniform B2 { vec4 v; } b2;
layout(location = 0) flat in vec4 last;
layout(location = 0) out vec4 o;
void main() {
    int x = int(gl_FragCoord.x), i = int(gl_FragCoord.y) * 682 + 1;
    o = x == 0 ? last : x == 1 ? b0.v[i] : x == 2 ? b1.v[i] : b2.v;
}

//@ tex.frag
#version 450
layout(set = 0, binding = 0) uniform B { vec4 uv; vec4 lod; } b;   // scale, offset
layout(set = 0, binding = 1) uniform texture2D t;
layout(set = 0, binding = 2) uniform sampler s;
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 o;
void main() { o = texture(sampler2D(t, s), uv * b.uv.xy + b.uv.zw); }

//@ fetch.frag
#version 450
layout(set = 0, binding = 0) uniform B { ivec4 at; } b;             // offset, lod
layout(set = 0, binding = 1) uniform texture2D t;
layout(location = 0) out vec4 o;
void main() { o = texelFetch(t, ivec2(gl_FragCoord.xy) + b.at.xy, b.at.z); }

//@ fetch_u.frag
#version 450
layout(set = 0, binding = 0) uniform B { ivec4 at; } b;
layout(set = 0, binding = 1) uniform utexture2D t;
layout(location = 0) out uvec4 o;
void main() { o = texelFetch(t, ivec2(gl_FragCoord.xy) + b.at.xy, b.at.z); }

//@ fetch_ms.frag
#version 450
layout(set = 0, binding = 0) uniform B { ivec4 at; } b;
layout(set = 0, binding = 1) uniform texture2DMS t;
layout(location = 0) out vec4 o;
void main() { o = texelFetch(t, ivec2(gl_FragCoord.xy), b.at.z); }

//@ shadow.frag
#version 450
layout(set = 0, binding = 0) uniform B { vec4 ref; } b;
layout(set = 0, binding = 1) uniform texture2D t;
layout(set = 0, binding = 2) uniform samplerShadow s;
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 o;
void main() { o = vec4(texture(sampler2DShadow(t, s), vec3(uv, b.ref.x))); }

//@ count.frag
// A pixel shader that writes a storage buffer.
#version 450
layout(std430, set = 0, binding = 0) buffer S { uint n; uint last; } s;
void main() { atomicAdd(s.n, 1); }

//@ input.vert
// 16 streams, one number of each; pixel x = vertex, y = instance.
#version 450
layout(location = 0) in float v[16];
layout(location = 17) in vec4 color;
layout(location = 19) in uvec4 numbers;
layout(location = 22) in vec4 packed;
layout(location = 25) in ivec4 missing;
layout(set = 0, binding = 0) uniform B { vec4 size; uvec4 pick; } b;
layout(location = 0) out vec4 o;
void main() {
    uint p = b.pick.x;
    o = p < 16u ? vec4(v[p]) : p == 16u ? color : p == 17u ? vec4(numbers) : p == 18u ? packed : p == 19u ? vec4(missing) : vec4(gl_VertexIndex, gl_InstanceIndex, 0, 0);
    gl_Position = vec4((vec2(gl_VertexIndex, gl_InstanceIndex) + 0.5) / b.size.xy * vec2(2, -2) + vec2(-1, 1), 0.5, 1);
    gl_PointSize = 1.0;
}

//@ input16.vert
// The same for a GPU with 16 attributes.
#version 450
layout(location = 0) in float v[16];
layout(set = 0, binding = 0) uniform B { vec4 size; uvec4 pick; } b;
layout(location = 0) out vec4 o;
void main() {
    uint p = b.pick.x;
    o = p < 16u ? vec4(v[p]) : vec4(gl_VertexIndex, gl_InstanceIndex, 0, 0);
    gl_Position = vec4((vec2(gl_VertexIndex, gl_InstanceIndex) + 0.5) / b.size.xy * vec2(2, -2) + vec2(-1, 1), 0.5, 1);
    gl_PointSize = 1.0;
}

//@ base.vert
// Vertex and instance numbers as Direct3D has them: without the base.
#version 460
layout(set = 0, binding = 0) uniform B { vec4 size; } b;
layout(location = 0) out vec4 o;
void main() {
    vec2 id = vec2(gl_VertexIndex - gl_BaseVertex, gl_InstanceIndex - gl_BaseInstance);
    o = vec4(id, gl_VertexIndex, gl_InstanceIndex);
    gl_Position = vec4((id + 0.5) / b.size.xy * vec2(2, -2) + vec2(-1, 1), 0.5, 1);
    gl_PointSize = 1.0;
}

//@ pass.frag
#version 450
layout(location = 0) flat in vec4 c;
layout(location = 0) out vec4 o;
void main() { o = c; }

//@ point.vert
#version 450
void main() { gl_Position = vec4(0, 0, 0.5, 1); gl_PointSize = 1.0; }

//@ layers.geom
// A point becomes four rectangles that fill viewport i of layer i.
#version 450
layout(points) in;
layout(triangle_strip, max_vertices = 16) out;
layout(set = 0, binding = 0) uniform B { vec4 color[4]; } b;
layout(location = 0) flat out vec4 c;
void main() {
    for (int i = 0; i < 4; ++i) {
        for (int j = 0; j < 4; ++j) {
            gl_Position = vec4((j & 1) * 2 - 1, 1 - (j >> 1) * 2, 0.5, 1);
            gl_Layer = i;
            gl_ViewportIndex = i;
            c = b.color[i];
            EmitVertex();
        }
        EndPrimitive();
    }
}

//@ mix.comp
// All the kinds of storage a compute shader has.
#version 450
layout(local_size_x = 4) in;
layout(set = 2, binding = 0) uniform B { uvec4 k; } b;
layout(std430, set = 2, binding = 1) readonly buffer In { uint v[]; } src;
layout(std430, set = 0, binding = 1) buffer Out { uint v[]; } dst;
layout(set = 0, binding = 2, r32ui) uniform uimage2D image;
layout(set = 0, binding = 3, r32f) uniform imageBuffer typed;
layout(std430, set = 0, binding = 4) buffer Counter { uint n; } counter;
void main() {
    uint i = gl_GlobalInvocationID.x;
    dst.v[i] = src.v[i] * b.k.x + b.k.y;
    imageStore(image, ivec2(i, 1), uvec4(i + 100));
    imageStore(typed, int(i), vec4(float(i) * 0.5));
    atomicAdd(counter.n, 1);
}

//@ step.comp
// v = v * 3 + k: wrong when two of them are not one after the other.
#version 450
layout(local_size_x = 16) in;
layout(set = 0, binding = 0) uniform B { uvec4 k; } b;
layout(std430, set = 0, binding = 1) buffer S { uint v[]; } s;
void main() { uint i = gl_GlobalInvocationID.x; s.v[i] = s.v[i] * 3 + b.k.x; }

//@ shapes.comp
// Textures of all shapes.
#version 450
layout(local_size_x = 1) in;
layout(set = 0, binding = 0) uniform texture1D t1;
layout(set = 0, binding = 1) uniform texture1DArray t1a;
layout(set = 0, binding = 2) uniform texture2DArray t2a;
layout(set = 0, binding = 3) uniform texture3D t3;
layout(set = 0, binding = 4) uniform textureCube tc;
layout(set = 0, binding = 5) uniform sampler s;
layout(set = 0, binding = 6) uniform texture2DArray one;           // a plain 2D view is bound here
layout(set = 0, binding = 7) uniform texture2D group[3];           // slots n, n + 1, n + 2
layout(std430, set = 0, binding = 8) buffer S { float v[]; } o;
void main() {
    o.v[0] = texelFetch(t1, 1, 0).x;
    o.v[1] = texelFetch(t1a, ivec2(1, 1), 0).x;
    o.v[2] = texelFetch(t2a, ivec3(1, 0, 2), 0).x;
    o.v[3] = texelFetch(t3, ivec3(0, 1, 1), 0).x;
    o.v[4] = textureLod(samplerCube(tc, s), vec3(1, 0, 0), 0).x;
    o.v[5] = textureLod(samplerCube(tc, s), vec3(0, 0, -1), 0).x;
    o.v[6] = texelFetch(one, ivec3(1, 0, 0), 0).x;
    o.v[7] = texelFetch(group[0], ivec2(0), 0).x;
    o.v[8] = texelFetch(group[1], ivec2(0), 0).x;
    o.v[9] = texelFetch(group[2], ivec2(0), 0).x;
}

//@ empty.comp
// Every kind of read from a slot with nothing in it.
#version 450
layout(local_size_x = 1) in;
layout(set = 0, binding = 0) uniform B { vec4 v[4]; } b;
layout(set = 0, binding = 1) uniform texture2D t;
layout(set = 0, binding = 2) uniform textureCube tc;
layout(set = 0, binding = 8) uniform utexture2DArray tu;
layout(set = 0, binding = 3) uniform itextureBuffer typed;
layout(std430, set = 0, binding = 4) readonly buffer R { vec4 v[]; } raw;
layout(set = 0, binding = 5, r32f) uniform image2D image;
layout(set = 0, binding = 6) uniform sampler s;
layout(std430, set = 0, binding = 7) buffer S { vec4 v[]; } o;
void main() {
    o.v[0] = b.v[2];
    o.v[1] = textureLod(sampler2D(t, s), vec2(0.5), 0);
    o.v[2] = vec4(textureLod(samplerCube(tc, s), vec3(1, 0, 0), 0).xyz, texelFetch(tu, ivec3(0), 0).x);
    o.v[3] = vec4(texelFetch(typed, 0).xyz, 0);
    o.v[4] = raw.v[1];
    imageStore(image, ivec2(0), vec4(1));
    o.v[5] = vec4(7);
}

//@ halve.comp
#version 450
// The next level of a texture array: t0 all levels, t1 the first one alone, u0 the level to make, known by its size. w comes from the first level.
layout(local_size_x = 1, local_size_y = 1) in;
layout(set = 0, binding = 0) uniform texture2DArray source;
layout(set = 0, binding = 2) uniform texture2DArray top;
layout(set = 0, binding = 1, rgba32f) uniform writeonly image2DArray target;
void main()
{
	ivec3 at = ivec3(gl_GlobalInvocationID);
	int level = textureSize(source, 0).x / imageSize(target).x;
	int from = findLSB(level) - 1;
	vec4 sum = texelFetch(source, ivec3(at.xy * 2, at.z), from) + texelFetch(source, ivec3(at.xy * 2 + ivec2(1, 0), at.z), from)
		+ texelFetch(source, ivec3(at.xy * 2 + ivec2(0, 1), at.z), from) + texelFetch(source, ivec3(at.xy * 2 + ivec2(1, 1), at.z), from);
	imageStore(target, at, vec4(sum.xyz * 0.25, texelFetch(top, ivec3(0, 0, at.z), 0).w));
}
