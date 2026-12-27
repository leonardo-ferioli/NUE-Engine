#include "run.hpp"

namespace integer_test {
namespace {
// One bit at a time, CF set at the start as the guest's functions do.
void step(int digit, int bits, uint32_t& v, uint32_t& cf) {
    const uint32_t top = 1u << (bits - 1), mask = top | (top - 1), high = (v & top) != 0, low = v & 1;
    const bool left = digit == 0 || digit == 2 || digit == 4;                                      // rol ror rcl rcr shl shr - sar
    const uint32_t in = digit == 0 ? high : digit == 1 ? low : digit == 2 || digit == 3 ? cf : digit == 7 ? high : 0;
    v = left ? ((v << 1) | in) & mask : (v >> 1) | (in ? top : 0);
    cf = left ? high : low;
}
}  // namespace

void run_shifts(Run& r) {
    X86Context& c = r.ctx();
    for (int digit = 0; digit < 8; ++digit) {
        if (digit == 6) continue;
        for (const int bits : {8, 16, 32}) {
            const std::string name = "shift_" + std::to_string(digit) + "_" + std::to_string(bits);
            const uint32_t mask = bits == 32 ? 0xFFFFFFFFu : (1u << bits) - 1;
            for (const uint32_t v : kCorners)
                for (const uint32_t count : {0u, 1u, 7u, 8u, 9u, 15u, 16u, 17u, 31u, 32u, 33u, 0xFFFFFF05u}) {
                    uint32_t want = v & mask, cf = 1;
                    for (uint32_t n = 0; n < count % 32; ++n) step(digit, bits, want, cf);
                    const uint32_t got = r.call(name, {v, count});
                    CHECK_EQ(got, (v & ~mask) | want);
                    if (count % 32 <= uint32_t(bits) || digit < 4 || digit == 7) CHECK_EQ(c.ecx.u32, cf);      // beyond, the manual leaves CF of shl and shr open
                }
        }
    }
    for (const uint32_t low : kCorners)
        for (const uint32_t high : kCorners)
            for (const uint32_t count : {0u, 1u, 13u, 31u}) {
                const uint64_t v = uint64_t(high) << 32 | low;
                CHECK_EQ(r.call("allshl", {low, high, count}), uint32_t(v << count));
                CHECK_EQ(c.edx.u32, uint32_t(v << count >> 32));
                CHECK_EQ(r.call("allshr", {low, high, count}), uint32_t(v >> count));
                CHECK_EQ(c.edx.u32, uint32_t(int32_t(high) >> count));
                CHECK_EQ(r.call("rotate_pair", {low, high}), uint32_t(v >> 1));
                CHECK_EQ(c.edx.u32, high >> 1);
            }
    r.guest.put(kData, 0x80000001);
    r.guest.put(kData + 4, 0x001E8018);
    r.guest.put(kData + 8, 0x40000003);
    r.call("in_memory", {kData});
    CHECK_EQ(r.guest.get(kData), 0xEE000000u);                       // 0x00000002 >> 8, with 0xEE from above
    CHECK_EQ(r.guest.get(kData + 4), 0x00E1F003u);
    CHECK_EQ(r.guest.get(kData + 8), 0x80000006u);
    CHECK_EQ(r.call("by_constants_of_zero", {0x12345678}), 0x12345678u);
    CHECK_EQ(c.ecx.u32, 1u);
}

}  // namespace integer_test
