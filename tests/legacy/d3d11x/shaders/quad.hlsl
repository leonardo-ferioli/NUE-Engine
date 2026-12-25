// The plain tool of the drawing tests: a rectangle from the constants, no vertex buffer, coloured and textured.
cbuffer Quad : register(b1) { float4 rect; float4 colour; float depth; float textured; float level; float spin; };
Texture2D<float4> image : register(t0);
SamplerState s : register(s0);
struct Mid { float4 position : SV_Position; float2 uv : TEXCOORD0; float4 colour : COLOR0; };
Mid vs(uint id : SV_VertexID, uint instance : SV_InstanceID) {
    Mid m;
    float2 c = float2(id & 1, id >> 1);
    m.position = float4(lerp(rect.xy, rect.zw, c) + float2(0.1, 0.05) * instance, depth, 1);
    m.uv = c; m.colour = colour * (1 - 0.25 * instance);
    return m;
}
struct Two { float4 a : SV_Target0; float4 b : SV_Target1; };
Two ps(Mid m) {
    Two o;
    o.a = m.colour;
    if (textured != 0) o.a *= image.SampleLevel(s, m.uv, level);
    o.b = float4(m.uv, 0, 1);
    return o;
}
