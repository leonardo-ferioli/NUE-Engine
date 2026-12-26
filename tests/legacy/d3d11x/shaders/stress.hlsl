// One pixel shader with as many kinds of instruction as fit: loops, switch, integers, bits, comparison sampling, gather, load, queries, derivatives, depth.
Texture2DArray<float4> layers : register(t1);
Texture2D<float> shadow : register(t2);
TextureCube<float4> sky : register(t3);
Texture3D<float4> volume : register(t4);
Texture2DMS<float4> samples : register(t5);
Buffer<uint4> typed : register(t6);
struct Light { float4 position; float3 colour; uint kind; };
StructuredBuffer<Light> lights : register(t7);
ByteAddressBuffer raw : register(t8);
SamplerState point_clamp : register(s0);
SamplerComparisonState compare : register(s1);
cbuffer Params : register(b0) { float4 a; float4 b; int4 i; uint4 u; };
static const float4 kernel[4] = { float4(1, 0, 0, 0.5), float4(0, 1, 0, 0.25), float4(0, 0, 1, 0.125), float4(1, 1, 1, 0.0625) };
struct Out { float4 colour : SV_Target0; uint4 id : SV_Target1; float depth : SV_Depth; };
Out ps(float4 position : SV_Position, float3 n : NORMAL, float2 uv : TEXCOORD0, noperspective float4 np : TEXCOORD3, bool front : SV_IsFrontFace) {
    Out o;
    float4 sum = 0;
    [loop] for (uint k = 0; k < u.x; ++k) {
        Light l = lights[k];
        if (l.kind == 3) continue;
        switch (l.kind) {
            case 0: sum.rgb += l.colour; break;
            case 1: case 2: sum.rgb += l.colour * saturate(dot(n, normalize(l.position.xyz - position.xyz))); break;
            default: sum += kernel[k & 3]; break;
        }
        if (sum.r > 8) break;
    }
    sum += layers.SampleBias(point_clamp, float3(uv, 2), b.x, int2(1, -2)) + sky.SampleGrad(point_clamp, n, ddx(n), ddy(n)) + volume.Load(int4(i.xyz, 0));
    sum.a += shadow.SampleCmp(compare, uv, a.z) + shadow.SampleCmpLevelZero(compare, uv, a.w, int2(3, 1)) + dot(shadow.GatherCmp(compare, uv, a.x), 0.25);
    sum += layers.GatherGreen(point_clamp, float3(uv, 0)) + samples.Load(int2(position.xy), 1) + typed.Load(i.w);
    uint w, h, levels, count; layers.GetDimensions(1, w, h, count, levels);
    uint bits = (countbits(u.y) << (u.z & 7)) ^ reversebits(u.w) ^ firstbithigh(u.y) ^ firstbitlow(u.w) ^ (u.y / max(u.z, 1)) ^ (u.y % 7);
    int s = max(i.x * i.y, i.z) >> 2;
    o.id = uint4(bits + raw.Load(u.x & ~3u), w * h + levels + count, uint(s), f32tof16(a.x) | (uint(f16tof32(u.y)) << 16));
    o.colour = front ? sum * np : frac(sum) + sin(a) * cos(b) + sqrt(abs(a)) + exp2(b) - log2(abs(a) + 1) + rsqrt(abs(b) + 1) + round(a) + floor(b) + ceil(a) + trunc(b);
    o.depth = position.z * position.w + shadow.CalculateLevelOfDetail(point_clamp, uv);
    return o;
}

struct Mid { float4 position : SV_Position; float3 n : NORMAL; float2 uv : TEXCOORD0; noperspective float4 np : TEXCOORD3; };
Mid vs(uint id : SV_VertexID) {   // one triangle over everything, at an angle
    Mid m;
    float2 c = float2(id == 1 ? 3 : -1, id == 2 ? 3 : -1);
    float w = 1 + 0.25 * id;
    m.position = float4(c * w, 0.5 * w, w);
    m.n = normalize(float3(c, 1.5)); m.uv = c * 0.5 + 0.5; m.np = float4(c, id, 1);
    return m;
}
