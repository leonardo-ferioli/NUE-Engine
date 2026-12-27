// Pieces of registers: a write of 8 or 16 bits keeps the rest, and a condition asks about the size of the operand.
#pragma once
#include "guest.hpp"

namespace integer_test {
inline void add_partial(Guest& a) {
    a.function("mix");                                          // (v): al = al + (ah = al), then the upper half stays
    a.argument(eax, 0);
    a.mov(ah, al);
    a.add(al, ah);
    a.op(ZYDIS_MNEMONIC_XCHG, {al, ah});
    a.ret();
    a.function("sixteen");                                      // (a, b): a 16-bit add whose carry goes into the upper half by hand
    a.argument(eax, 0);
    a.argument(edx, 1);
    a.add(ax, dx);
    a.raw({0x0F, 0x92, 0xC1});                                  // setb cl
    a.op(ZYDIS_MNEMONIC_SHR, {edx, imm(16)});
    a.op(ZYDIS_MNEMONIC_ROL, {eax, imm(16)});
    a.raw({0x80, 0xF9, 0x01, 0xF5});                            // cmp cl, 1; cmc: CF = cl
    a.adc(ax, dx);
    a.op(ZYDIS_MNEMONIC_ROL, {eax, imm(16)});
    a.ret();
    a.function("extend");                                       // (v): cbw cwde, and cwd in edx
    a.argument(eax, 0);
    a.mov(edx, imm(0x77770000));
    a.raw({0x66, 0x98});                                        // cbw
    a.raw({0x66, 0x99});                                        // cwd
    a.raw({0x98});                                              // cwde
    a.ret();
    a.function("extend_cdq");
    a.argument(eax, 0);
    a.raw({0x99});
    a.mov(eax, edx);
    a.ret();
    a.function("swap");                                         // bswap, and xchg of whole registers
    a.argument(eax, 0);
    a.argument(edx, 1);
    a.raw({0x0F, 0xC8});
    a.op(ZYDIS_MNEMONIC_XCHG, {eax, edx});
    a.ret();
    a.function("translate");                                    // (table, v): xlat, and the upper bytes stay
    a.push(ebx);
    a.mov(ebx, mem(esp, 8));
    a.mov(eax, mem(esp, 12));
    a.raw({0xD7});
    a.pop(ebx);
    a.ret();
    a.function("store_pieces");                                 // (p, v): ah at p, ax at p + 2, a constant byte at p + 1, a constant word at p + 4
    a.argument(edx, 0);
    a.argument(eax, 1);
    a.mov(mem(edx, 0, 1), ah);
    a.mov(mem(edx, 2, 2), ax);
    a.raw({0xC6, 0x42, 0x01, 0x99});
    a.raw({0x66, 0xC7, 0x42, 0x04, 0xCD, 0xAB});
    a.ret();
    a.function("lea_forms");                                    // (a, b): lea of 32 bits, of 16, and with a 16-bit address
    a.argument(eax, 0);
    a.argument(ecx, 1);
    a.lea(edx, mem_index(eax, ecx, 4, -8));
    a.raw({0x66, 0x8D, 0x04, 0x08});                            // lea ax, [eax + ecx]
    a.push(ebx);
    a.push(esi);
    a.mov(ebx, ecx);
    a.mov(esi, imm(0xFFFF0003));
    a.raw({0x67, 0x8D, 0x48, 0x10});                            // lea ecx, [bx + si + 0x10]
    a.pop(esi);
    a.pop(ebx);
    a.ret();
    a.function("selectors");                                    // (v): mov ds, push fs, pop gs, les
    a.argument(eax, 0);
    a.raw({0x8E, 0xD8});                                        // mov ds, ax
    a.raw({0x1E, 0x0F, 0xA1});                                  // push ds; pop fs
    a.raw({0x8C, 0xE1});                                        // mov ecx, fs
    a.raw({0x89, 0x44, 0x24, 0x04});                            // mov [esp + 4], eax
    a.raw({0x66, 0xC7, 0x44, 0x24, 0x08, 0x28, 0x00});          // mov word ptr [esp + 8], 0x28
    a.raw({0xC4, 0x54, 0x24, 0x04});                            // les edx, [esp + 4]
    a.ret();
}
}  // namespace integer_test
