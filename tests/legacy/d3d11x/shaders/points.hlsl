// A geometry shader that turns points into quads in one layer of an array.
cbuffer View : register(b0) { float4 size; };
struct In { float4 position : SV_Position; float2 uv : TEXCOORD0; float4 colour : COLOR0; };
struct Out { float4 position : SV_Position; float2 uv : TEXCOORD0; float4 colour : COLOR0; uint layer : SV_RenderTargetArrayIndex; };
[maxvertexcount(4)]
void gs(point In p[1], uint id : SV_PrimitiveID, inout TriangleStream<Out> stream) {
    for (uint i = 0; i < 4; ++i) {
        Out o;
        o.position = p[0].position + float4(i & 1 ? size.x : -size.x, i & 2 ? size.y : -size.y, 0, 0);
        o.uv = p[0].uv; o.colour = p[0].colour; o.layer = id;
        stream.Append(o);
    }
    stream.RestartStrip();
}
