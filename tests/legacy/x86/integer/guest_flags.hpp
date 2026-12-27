// Flags that live from one instruction to a later one: across moves, calls, returns, and shifts whose count is 0.
#pragma once
#include "guest.hpp"

namespace integer_test {
inline void add_flags(Guest& a) {
    a.function("sub64");                                        // (a, b), 64 bits each: the borrow passes a lea and a mov
    a.argument(eax, 0);
    a.argument(edx, 1);
    a.sub(eax, mem(esp, 12));
    a.lea(ecx, mem(eax, 100));
    a.mov(ecx, eax);
    a.sbb(edx, mem(esp, 16));
    a.ret();
    a.function("neg64");
    a.argument(eax, 0);
    a.argument(edx, 1);
    a.op(ZYDIS_MNEMONIC_NEG, {eax});
    a.adc(edx, imm(0));
    a.op(ZYDIS_MNEMONIC_NEG, {edx});
    a.ret();
    a.function("carry_result");                                 // returns its answer in CF: whether the argument is below 10
    a.cmp(mem(esp, 4), imm(10));
    a.ret();
    a.function("carry_user");                                   // (v): 1 or 0 by the CF of the function above
    a.push(mem(esp, 4));
    a.call("carry_result");
    a.lea(esp, mem(esp, 4));                                    // no flags, as an add would change
    a.set(2, 0);                                                // setb al
    a.raw({0x0F, 0xB6, 0xC0});                                  // movzx eax, al
    a.ret();
    a.function("starts_with_jne");                              // as the check of esp in debug builds
    a.jcc(5, "starts_with_jne.other");
    a.mov(eax, imm(1));
    a.ret();
    a.label("starts_with_jne.other");
    a.mov(eax, imm(2));
    a.ret();
    a.function("compare_then_call");                            // (a, b)
    a.argument(eax, 0);
    a.cmp(eax, mem(esp, 8));
    a.call("starts_with_jne");
    a.ret();
    a.function("compare_then_jump");                            // the same as a tail call
    a.argument(eax, 0);
    a.cmp(eax, mem(esp, 8));
    a.jmp("starts_with_jne");
    a.function("shift_or_keep");                                // (v, count): ZF of the shift, or of the comparison before it when the count is 0
    a.argument(eax, 0);
    a.argument(ecx, 1);
    a.cmp(ecx, ecx);
    a.op(ZYDIS_MNEMONIC_SHL, {eax, cl});
    a.set(4, 0);                                                // setz al
    a.raw({0x0F, 0xB6, 0xC0});
    a.ret();
    a.function("carry_and_inc");                                // stc, inc, dec, setb
    a.argument(eax, 0);
    a.raw({0xF9, 0x40, 0x40, 0x48});
    a.set(2, 1);                                                // setb cl
    a.raw({0x0F, 0xB6, 0xC1});
    a.ret();
    a.function("carry_games");                                  // stc clc cmc between adc: 5
    a.mov(eax, imm(0));
    a.raw({0xF9}); a.adc(eax, imm(0));                          // 1
    a.raw({0xF8}); a.adc(eax, eax);                             // 2
    a.raw({0xF9, 0xF5}); a.adc(eax, imm(0));                    // 2
    a.raw({0xF5}); a.adc(eax, eax);                             // 5
    a.ret();
    a.function("after_sahf");                                   // (ah): setb setz setp sets, a byte each
    a.raw({0x8A, 0x64, 0x24, 0x04});                            // mov ah, [esp + 4]
    a.mov(ecx, imm(0));
    a.mov(edx, imm(0));
    a.raw({0x9E});
    a.set(2, 1); a.set(4, 5); a.set(10, 2); a.set(8, 6);        // cl ch dl dh
    a.op(ZYDIS_MNEMONIC_SHL, {edx, imm(16)});
    a.op(ZYDIS_MNEMONIC_OR, {edx, ecx});
    a.mov(eax, edx);
    a.ret();
    a.function("lahf_of_sub");                                  // (a, b), bytes: ah after the subtraction
    a.argument(eax, 0);
    a.op(ZYDIS_MNEMONIC_SUB, {al, mem(esp, 8, 1)});
    a.raw({0x9F, 0x0F, 0xB6, 0xC4});                            // lahf; movzx eax, ah
    a.ret();
    a.function("sign_of_byte");                                 // (v): js after test dl, dl asks for bit 7
    a.argument(edx, 0);
    a.zero(eax);
    a.test(dl, dl);
    a.jcc(8, "sign_of_byte.end");
    a.mov(eax, imm(1));
    a.label("sign_of_byte.end");
    a.ret();
    a.function("setb_after_sbb");                               // (a, b): the borrow of a - b - 1
    a.argument(eax, 0);
    a.raw({0xF9});
    a.sbb(eax, mem(esp, 8));
    a.set(2, 0);
    a.raw({0x0F, 0xB6, 0xC0});
    a.ret();

    // ---- loops that count in ecx
    a.function("sum_down");                                     // (n): n + ... + 1 with jecxz and loop
    a.argument(ecx, 0);
    a.zero(eax);
    a.raw({0xE3, 0x04});                                        // jecxz to the ret
    a.add(eax, ecx);                                            // two bytes, and two of the loop
    a.raw({0xE2, 0xFC});
    a.ret();
    a.function("find_byte");                                    // (text, n, byte): elements left when it was found, with loopne
    a.argument(edx, 0);
    a.argument(ecx, 1);
    a.argument(eax, 2);
    a.op(ZYDIS_MNEMONIC_DEC, {edx});
    a.label("find_byte.next");
    a.op(ZYDIS_MNEMONIC_INC, {edx});
    a.cmp(al, mem(edx, 0, 1));
    a.raw({0xE0, int(a.at("find_byte.next") - (a.here() + 2)) & 255});
    a.mov(eax, ecx);
    a.ret();
    a.function("skip_byte");                                    // (text, n, byte): the same with loope
    a.argument(edx, 0);
    a.argument(ecx, 1);
    a.argument(eax, 2);
    a.op(ZYDIS_MNEMONIC_DEC, {edx});
    a.label("skip_byte.next");
    a.op(ZYDIS_MNEMONIC_INC, {edx});
    a.cmp(al, mem(edx, 0, 1));
    a.raw({0xE1, int(a.at("skip_byte.next") - (a.here() + 2)) & 255});
    a.mov(eax, ecx);
    a.ret();
    a.function("count_in_cx");                                  // (n): rounds of a loop with the prefix 67, and the upper half of ecx stays
    a.argument(ecx, 0);
    a.zero(eax);
    a.raw({0x67, 0xE3, 0x04});                                  // jcxz
    a.raw({0x40});                                              // inc eax
    a.raw({0x67, 0xE2, 0xFC});                                  // loop, over cx
    a.mov(edx, ecx);
    a.ret();
}
}  // namespace integer_test
