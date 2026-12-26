// A resolve written by hand, the way titles of the console do it: the fragment mask first, then the colours it names. And where the samples are.
Texture2DMS<float4> colour : register(t0);
Texture2D<uint> mask : register(t127);
RWTexture2D<float4> resolved : register(u0);
RWTexture2D<float4> positions : register(u1);
[numthreads(8, 8, 1)]
void cs(uint3 id : SV_DispatchThreadID) {
    uint width, height, samples;
    colour.GetDimensions(width, height, samples);
    uint fragments = mask.Load(int3(id.xy, 0)), bits = samples == 2 ? 1 : samples == 4 ? 2 : 4;
    float4 sum = 0;
    for (uint i = 0; i < samples; ++i) sum += colour.Load(id.xy, fragments >> (i * bits) & ((1u << bits) - 1)) * (i + 1);
    resolved[id.xy] = sum;
    positions[id.xy] = float4(colour.GetSamplePosition(id.x % samples), colour.GetSamplePosition(id.x).yx);
}
