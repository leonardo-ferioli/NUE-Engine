// Multiplies and divides: the wide results, the flags that say so, and the faults.
#pragma once
#include "guest.hpp"

namespace integer_test {
inline void add_muldiv(Guest& a) {
    a.function("mul32");                                        // edx:eax
    a.argument(eax, 0);
    a.op(ZYDIS_MNEMONIC_MUL, {mem(esp, 8)});
    a.set(0, 1);                                                // seto cl
    a.ret();
    a.function("imul32");
    a.argument(eax, 0);
    a.argument(edx, 1);
    a.op(ZYDIS_MNEMONIC_IMUL, {edx});
    a.set(2, 1);                                                // setb cl: the same as OF
    a.ret();
    a.function("mul16");                                        // dx:ax, and the upper halves stay
    a.argument(eax, 0);
    a.argument(ecx, 1);
    a.mov(edx, imm(0xABCD0000));
    a.raw({0x66, 0xF7, 0xE1});
    a.ret();
    a.function("imul8");                                        // ax
    a.argument(eax, 0);
    a.argument(ecx, 1);
    a.raw({0xF6, 0xE9});
    a.ret();
    a.function("imul_forms");                                   // (a, b): a * b * -7 * 1000 in 32 bits, over the forms with two and three operands
    a.argument(eax, 0);
    a.op(ZYDIS_MNEMONIC_IMUL, {eax, mem(esp, 8)});
    a.raw({0x6B, 0xC8, 0xF9});                                  // imul ecx, eax, -7
    a.raw({0x69, 0xC1}); a.word(1000);                          // imul eax, ecx, 1000
    a.ret();
    a.function("imul16_forms");                                 // (a, b): the same with 16 bits, by -300
    a.argument(eax, 0);
    a.argument(ecx, 1);
    a.raw({0x66, 0x0F, 0xAF, 0xC1});
    a.raw({0x66, 0x69, 0xC0, 0xD4, 0xFE});
    a.ret();
    a.function("div64");                                        // (low, high, by): eax and edx
    a.argument(eax, 0);
    a.argument(edx, 1);
    a.op(ZYDIS_MNEMONIC_DIV, {mem(esp, 12)});
    a.ret();
    a.function("idiv32");                                       // (a, by) as C divides
    a.argument(eax, 0);
    a.argument(ecx, 1);
    a.raw({0x99, 0xF7, 0xF9});
    a.ret();
    a.function("div16");                                        // (dx:ax, by)
    a.argument(eax, 0);
    a.mov(edx, eax);
    a.op(ZYDIS_MNEMONIC_SHR, {edx, imm(16)});
    a.argument(ecx, 1);
    a.raw({0x66, 0xF7, 0xF1});
    a.ret();
    a.function("idiv8");                                        // (ax, by): al, ah
    a.argument(eax, 0);
    a.argument(ecx, 1);
    a.raw({0xF6, 0xF9});
    a.ret();
    a.function("flags_over_a_fault");                           // stc; div by the argument; the carry is still there when the machine lets the code go on
    a.argument(ecx, 0);
    a.mov(eax, imm(100));
    a.zero(edx);
    a.raw({0xF9, 0xF7, 0xF1});
    a.set(2, 0);
    a.raw({0x0F, 0xB6, 0xC0});
    a.ret();
    a.function("adjust");                                       // (ax): aam, then aad: the same number again. ax after aam in ecx
    a.argument(eax, 0);
    a.raw({0xD4, 0x0A});
    a.mov(ecx, eax);
    a.raw({0xD5, 0x0A});
    a.ret();
    a.function("add_decimal");                                  // (a, b): two digits each, daa. The hundreds in ah
    a.argument(eax, 0);
    a.op(ZYDIS_MNEMONIC_ADD, {al, mem(esp, 8, 1)});
    a.raw({0x27, 0x0F, 0x92, 0xC4});                            // daa; setb ah
    a.raw({0x0F, 0xB7, 0xC0});                                  // movzx eax, ax
    a.ret();
    a.function("aam_by_zero");
    a.mov(eax, imm(0x1234));
    a.raw({0xD4, 0x00});
    a.ret();
}
}  // namespace integer_test
