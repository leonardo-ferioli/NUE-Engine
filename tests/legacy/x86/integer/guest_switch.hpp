// Jump tables that the configuration names, at addresses of their own: guest.toml has them.
#pragma once
#include "guest.hpp"

namespace integer_test {
inline constexpr uint32_t kSwitch = 0x18000;

inline void add_switch(Guest& a) {
    // choose(n, v): 0 v + 1, 1 v * 2, 2 v - 1, 3 the first again, 4 a function of its own that the configuration did not hear of; above: 99
    a.label("choose");
    a.functions.push_back("choose");
    a.mov(eax, mem(esp, 4));
    a.mov(ecx, mem(esp, 8));                                    // 8 bytes
    a.raw({0x83, 0xF8, 0x04, 0x77, 0x43});                      // cmp eax, 4; ja 0x18050
    a.raw({0x8D, 0x49, 0x00});                                  // lea ecx, [ecx]
    a.raw({0xFF, 0x24, 0x85});                                  // 0x18010: jmp [table + eax * 4]
    a.address("choose.table");
    a.align(16);
    a.raw({0x8D, 0x41, 0x01, 0xC3});                            // 0x18020: lea eax, [ecx + 1]; ret
    a.align(16);
    a.raw({0x8D, 0x04, 0x09, 0xC3});                            // 0x18030: lea eax, [ecx + ecx]; ret
    a.align(16);
    a.raw({0x8D, 0x41, 0xFF, 0xC3});                            // 0x18040: lea eax, [ecx - 1]; ret
    a.align(16);
    a.raw({0xB8, 99, 0, 0, 0, 0xC3});                           // 0x18050: mov eax, 99; ret
    a.align(16);
    a.label("choose.table");
    a.word(0x18020); a.word(0x18030); a.word(0x18040); a.word(0x18020);
    a.address("choose.far");
    a.align(16);
    a.label("choose.far");
    a.functions.push_back("choose.far");
    a.raw({0x8D, 0x81, 0xE8, 0x03, 0x00, 0x00, 0xC3});          // lea eax, [ecx + 1000]; ret

    // countdown(n): n rounds through a jump backwards that a table takes
    while (a.here() < 0x18100) a.raw({0xCC});
    a.label("countdown");
    a.functions.push_back("countdown");
    a.raw({0x8B, 0x4C, 0x24, 0x04, 0x33, 0xC0, 0x66, 0x90});    // mov ecx, [esp + 4]; xor eax, eax; nop
    a.raw({0x40, 0x33, 0xD2, 0x49, 0x0F, 0x94, 0xC2, 0x90});    // 0x18108: inc eax; xor edx, edx; dec ecx; sete dl; nop
    a.raw({0xFF, 0x24, 0x95});                                  // 0x18110: jmp [table + edx * 4]
    a.address("countdown.table");
    a.align(16);
    a.raw({0xC3});                                              // 0x18120
    a.align(16);
    a.label("countdown.table");
    a.word(0x18108); a.word(0x18120);
}
}  // namespace integer_test
