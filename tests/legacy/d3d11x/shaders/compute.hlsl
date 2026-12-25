// Storage: structured, raw and typed views, append and consume, group shared memory, atomics, barriers.
struct Item { uint key; float3 value; };
StructuredBuffer<Item> source : register(t0);
RWStructuredBuffer<Item> sorted : register(u0);
RWByteAddressBuffer counters : register(u1);
RWTexture2D<float4> picture : register(u2);
RWTexture2D<uint> heads : register(u3);
AppendStructuredBuffer<uint> live : register(u4);
ConsumeStructuredBuffer<uint> dead : register(u5);
groupshared uint histogram[64];
groupshared Item scratch[8];
[numthreads(8, 4, 1)]
void cs(uint3 id : SV_DispatchThreadID, uint3 group : SV_GroupID, uint3 local : SV_GroupThreadID, uint index : SV_GroupIndex) {
    histogram[index] = 0;
    GroupMemoryBarrierWithGroupSync();
    Item it = source[id.x];
    uint before;
    InterlockedAdd(histogram[it.key & 63], 1, before);
    InterlockedMax(histogram[1], it.key);
    scratch[index & 7] = it;
    GroupMemoryBarrierWithGroupSync();
    Item other = scratch[(index + 1) & 7];
    other.value += asfloat(before);
    sorted[id.x] = other;
    counters.InterlockedAdd(4 * (it.key & 15), 1, before);
    counters.Store2(64 + 8 * id.x, uint2(before, histogram[index]));
    uint old; InterlockedCompareExchange(heads[id.xy], 0xffffffff, id.x, old);
    picture[id.xy] = float4(other.value, heads[local.xy + group.xy]);
    if (old == 1) live.Append(id.x); else sorted[id.x + 1024].key = dead.Consume();
    DeviceMemoryBarrier();
}
