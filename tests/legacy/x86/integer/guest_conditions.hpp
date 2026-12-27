// The sixteen conditions, after compares of 32 and of 8 bits, as setcc, jcc and cmovcc ask for them.
#pragma once
#include "guest.hpp"

namespace integer_test {
inline void add_conditions(Guest& a) {
    for (const bool bytes : {false, true}) {
        const int compare = bytes ? 0x38 : 0x39;                    // cmp cl, dl; cmp ecx, edx
        const std::string size = bytes ? "8" : "32";
        a.function("set_all_" + size);                              // (a, b, p): sixteen bytes at p
        a.argument(ecx, 0);
        a.argument(edx, 1);
        a.argument(eax, 2);
        a.raw({compare, 0xD1});
        for (int c = 0; c < 16; ++c) a.raw({0x0F, 0x90 | c, 0x40, c});                            // setcc [eax + c]
        a.ret();
        a.function("jump_all_" + size);                             // (a, b): bit c for each condition c whose jump is taken
        a.argument(ecx, 0);
        a.argument(edx, 1);
        a.zero(eax);
        for (int c = 0; c < 16; ++c) {
            const std::string here = "jump_all_" + size + "." + std::to_string(c);
            a.raw({compare, 0xD1});
            a.jcc(c, here + ".taken");
            a.jmp(here + ".behind");
            a.label(here + ".taken");
            a.raw({0x0D}); a.word(1u << c);                                                        // or eax, bit
            a.label(here + ".behind");
        }
        a.ret();
        a.function("move_all_" + size);                             // the same with cmovcc
        a.push(ebx);
        a.push(esi);
        a.mov(ecx, mem(esp, 12));
        a.mov(edx, mem(esp, 16));
        a.zero(eax);
        for (int c = 0; c < 16; ++c) {
            a.zero(ebx);
            a.mov(esi, imm(1u << c));
            a.raw({compare, 0xD1});
            a.raw({0x0F, 0x40 | c, 0xDE});                                                         // cmovcc ebx, esi
            a.op(ZYDIS_MNEMONIC_OR, {eax, ebx});
        }
        a.pop(esi);
        a.pop(ebx);
        a.ret();
    }
    a.function("other_block");                                      // (a, b, c): the condition is of the compare that ran, not of the one above it in the text
    a.argument(eax, 0);
    a.argument(edx, 1);
    a.argument(ecx, 2);
    a.test(ecx, ecx);
    a.jcc(5, "other_block.second");
    a.cmp(eax, edx);
    a.jmp("other_block.end");
    a.label("other_block.second");
    a.cmp(ecx, ecx);
    a.label("other_block.end");
    a.set(4, 0);
    a.raw({0x0F, 0xB6, 0xC0});
    a.ret();
    a.function("move_reads");                                       // (p): cmovnz that does not move; the processor reads all the same
    a.argument(ecx, 0);
    a.zero(eax);
    a.raw({0x0F, 0x45, 0x01});
    a.ret();
}
}  // namespace integer_test
