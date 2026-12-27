// Shifts of the three sizes by 1, by a constant and by cl, in registers and in memory, and the pairs that move 64 bits.
#pragma once
#include "guest.hpp"

namespace integer_test {
// (v, count) -> v after `F7 /digit`-like shifts by cl: one function for each instruction and size, `shift_<digit>_<bits>`, CF in ecx.
inline void add_shifts(Guest& a) {
    for (int digit = 0; digit < 8; ++digit) {
        if (digit == 6) continue;                               // the second encoding of shl: below
        for (const int bits : {8, 16, 32}) {
            a.function("shift_" + std::to_string(digit) + "_" + std::to_string(bits));
            a.argument(eax, 0);
            a.argument(ecx, 1);
            a.raw({0xF9});                                      // stc: rcl and rcr take it in
            if (bits == 16) a.raw({0x66});
            a.raw({bits == 8 ? 0xD2 : 0xD3, 0xC0 | digit << 3});
            a.set(2, 1);
            a.raw({0x0F, 0xB6, 0xC9});                          // movzx ecx, cl
            a.ret();
        }
    }
    a.function("allshl");                                       // (low, high, count below 32), as the compiler's helper
    a.argument(eax, 0);
    a.argument(edx, 1);
    a.argument(ecx, 2);
    a.raw({0x0F, 0xA5, 0xC2});                                  // shld edx, eax, cl
    a.raw({0xD3, 0xE0});
    a.ret();
    a.function("allshr");                                       // signed
    a.argument(eax, 0);
    a.argument(edx, 1);
    a.argument(ecx, 2);
    a.raw({0x0F, 0xAD, 0xD0});                                  // shrd eax, edx, cl
    a.raw({0xD3, 0xFA});
    a.ret();
    a.function("rotate_pair");                                  // 64 bits to the right by one through CF
    a.argument(eax, 0);
    a.argument(edx, 1);
    a.raw({0xD1, 0xEA, 0xD1, 0xD8});                            // shr edx, 1; rcr eax, 1
    a.ret();
    a.function("in_memory");                                    // (p): shl [p], 1; sar word [p + 4], 3; ror byte [p + 6], 4; shrd [p], eax, 8; the odd encoding of shl
    a.argument(ecx, 0);
    a.mov(eax, imm(0x000000EE));
    a.raw({0xD1, 0x21});
    a.raw({0x66, 0xC1, 0x79, 0x04, 0x03});
    a.raw({0xC0, 0x49, 0x06, 0x04});
    a.raw({0x0F, 0xAC, 0x01, 0x08});
    a.raw({0xD1, 0x71, 0x08});                                  // D1 /6 on [p + 8]
    a.ret();
    a.function("by_constants_of_zero");                         // (v): the flags of a comparison pass shifts by 0 and by 32
    a.argument(eax, 0);
    a.cmp(eax, eax);
    a.raw({0xC1, 0xE0, 0x00, 0xC1, 0xE8, 0x20, 0xC1, 0xC0, 0x00});
    a.set(4, 1);                                                // setz cl
    a.raw({0x0F, 0xB6, 0xC9});
    a.ret();
}
}  // namespace integer_test
