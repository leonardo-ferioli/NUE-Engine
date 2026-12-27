#include "run.hpp"

namespace integer_test {

void run_flags(Run& r) {
    for (const uint32_t al : {0u, 1u, 0x80000000u, 0xFFFFFFFFu})
        for (const uint32_t bl : {0u, 1u, 0x80000000u, 0xFFFFFFFFu})
            for (const uint32_t ah : {0u, 0x7FFFFFFFu, 0xFFFFFFFFu}) {
                const uint64_t a = uint64_t(ah) << 32 | al, b = uint64_t(5) << 32 | bl;
                const uint64_t low = r.call("sub64", {al, ah, bl, 5});
                CHECK((uint64_t(r.ctx().edx.u32) << 32 | low) == a - b);
                const uint64_t minus = r.call("neg64", {al, ah});
                CHECK((uint64_t(r.ctx().edx.u32) << 32 | minus) == 0 - a);
            }
    CHECK_EQ(r.call("carry_user", {9}), 1u);
    CHECK_EQ(r.call("carry_user", {10}), 0u);
    CHECK_EQ(r.call("carry_user", {0xFFFFFFFF}), 0u);
    for (const char* name : {"compare_then_call", "compare_then_jump"}) {
        CHECK_EQ(r.call(name, {5, 5}), 1u);
        CHECK_EQ(r.call(name, {5, 6}), 2u);
    }
    CHECK_EQ(r.call("shift_or_keep", {1, 0}), 1u);                  // the comparison's ZF: nothing touched it
    CHECK_EQ(r.call("shift_or_keep", {1, 32}), 1u);
    CHECK_EQ(r.call("shift_or_keep", {1, 1}), 0u);
    CHECK_EQ(r.call("shift_or_keep", {0x80000000, 1}), 1u);
    CHECK_EQ(r.call("carry_and_inc", {0xFFFFFFFF}), 1u);
    CHECK_EQ(r.call("carry_games"), 5u);
    for (uint32_t ah = 0; ah < 256; ++ah) CHECK_EQ(r.call("after_sahf", {ah}), (ah & 1) | (ah >> 6 & 1) << 8 | (ah >> 2 & 1) << 16 | (ah >> 7) << 24);
    CHECK_EQ(r.call("lahf_of_sub", {5, 5}), 0x46u);                 // ZF PF
    CHECK_EQ(r.call("lahf_of_sub", {0x10, 0x11}), 0x97u);           // SF AF PF CF: 0xFF
    CHECK_EQ(r.call("lahf_of_sub", {0x80, 0x01}), 0x12u);           // AF only: 0x7F has seven ones, and OF is not here
    CHECK_EQ(r.call("sign_of_byte", {0x80}), 0u);
    CHECK_EQ(r.call("sign_of_byte", {0xFFFFFF7F}), 1u);
    CHECK_EQ(r.call("setb_after_sbb", {5, 4}), 0u);
    CHECK_EQ(r.call("setb_after_sbb", {5, 5}), 1u);
    CHECK_EQ(r.call("setb_after_sbb", {0, 0xFFFFFFFF}), 1u);

    CHECK_EQ(r.call("sum_down", {0}), 0u);
    CHECK_EQ(r.call("sum_down", {100}), 5050u);
    std::memcpy(r.memory(kData), "abcabcd", 8);
    CHECK_EQ(r.call("find_byte", {kData, 7, 'd'}), 0u);
    CHECK_EQ(r.call("find_byte", {kData, 7, 'c'}), 4u);
    CHECK_EQ(r.call("find_byte", {kData, 7, 'x'}), 0u);
    std::memcpy(r.memory(kData), "    x  ", 8);
    CHECK_EQ(r.call("skip_byte", {kData, 7, ' '}), 2u);
    CHECK_EQ(r.call("count_in_cx", {0x00050003}), 3u);
    CHECK_EQ(r.ctx().edx.u32, 0x00050000u);
    CHECK_EQ(r.call("count_in_cx", {0x00050000}), 0u);              // jcxz looks at the lower half only
}

}  // namespace integer_test
