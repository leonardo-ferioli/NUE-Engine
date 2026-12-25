// The ordinary pair: constant buffers (one indexed at run time), a texture, a sampler, blending through alpha, a discard.
cbuffer Frame : register(b0) { float4x4 world_to_clip; float4 tint; };
cbuffer Palette : register(b3) { float4 colours[16]; };
Texture2D<float4> image : register(t0);
Texture2D<float4> overlay : register(t116);          // a slot far away: bindings have to stay dense
SamplerState linear_wrap : register(s2);
struct Vertex { float3 position : POSITION; float2 uv : TEXCOORD0; uint4 index : BLENDINDICES; };
struct Pixel { float4 position : SV_Position; float2 uv : TEXCOORD0; float4 colour : COLOR0; nointerpolation uint row : TEXCOORD1; };
Pixel vs(Vertex v, uint id : SV_VertexID) {
    Pixel p;
    p.position = mul(float4(v.position, 1), world_to_clip);
    p.uv = v.uv;
    p.colour = colours[v.index.x & 15] * tint;
    p.row = id;
    return p;
}
float4 ps(Pixel p) : SV_Target0 {
    float4 c = image.Sample(linear_wrap, p.uv) * p.colour + overlay.SampleLevel(linear_wrap, p.uv, 1);
    if (c.a < 0.25) discard;
    if (p.row & 1) c.rgb = c.bgr;
    return saturate(c);
}
