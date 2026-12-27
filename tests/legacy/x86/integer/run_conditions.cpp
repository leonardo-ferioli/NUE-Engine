#include "run.hpp"

namespace integer_test {

void run_conditions(Run& r) {
    for (const bool bytes : {false, true})
        for (const uint32_t a : kCorners)
            for (const uint32_t b : kCorners) {
                const std::string size = bytes ? "8" : "32";
                const uint32_t ua = bytes ? a & 0xFF : a, ub = bytes ? b & 0xFF : b;
                const int64_t sa = bytes ? int64_t(int8_t(a)) : int64_t(int32_t(a)), sb = bytes ? int64_t(int8_t(b)) : int64_t(int32_t(b)), top = bytes ? 0x7F : 0x7FFFFFFF;
                const uint32_t rest = (ua - ub) & (bytes ? 0xFF : 0xFFFFFFFF);
                bool even = true;
                for (uint32_t n = 0; n < 8; ++n) even ^= (rest >> n & 1) != 0;
                // o b z be s p l le: said of the numbers, not of the flags
                const bool yes[] = {sa - sb > top || sa - sb < -top - 1, ua < ub, ua == ub, ua <= ub, rest > uint32_t(top), even, sa < sb, sa <= sb};
                uint32_t want = 0;
                for (uint32_t n = 0; n < 8; ++n) want |= (yes[n] ? 1u : 2u) << 2 * n;
                r.call("set_all_" + size, {a, b, kData});
                uint32_t set = 0;
                bool only_bits = true;
                for (uint32_t n = 0; n < 16; ++n) { set |= uint32_t(*r.memory(kData + n) & 1) << n; only_bits &= *r.memory(kData + n) <= 1; }
                CHECK(only_bits);
                CHECK_EQ(set, want);
                CHECK_EQ(r.call("jump_all_" + size, {a, b}), want);
                CHECK_EQ(r.call("move_all_" + size, {a, b}), want);
            }
    CHECK_EQ(r.call("other_block", {5, 6, 0}), 0u);
    CHECK_EQ(r.call("other_block", {5, 5, 0}), 1u);
    CHECK_EQ(r.call("other_block", {5, 6, 1}), 1u);
    r.machine.hardware[0] = 77;
    CHECK_EQ(r.call("move_reads", {0xFD000000}), 0u);
    CHECK_EQ(r.machine.accesses.size(), size_t(2));
}

}  // namespace integer_test
