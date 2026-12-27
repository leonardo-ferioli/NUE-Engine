// The lock forms as interlocked functions and spin locks use them. The same functions run on memory, on its second view and on hardware.
#pragma once
#include "guest.hpp"

namespace integer_test {
inline void add_atomic(Guest& a) {
    a.function("exchange_add");                                 // (p, v): what was there
    a.argument(ecx, 0);
    a.argument(eax, 1);
    a.raw({0xF0, 0x0F, 0xC1, 0x01});
    a.ret();
    a.function("compare_exchange");                             // (p, new, expected): what was there; ZF in ecx
    a.argument(edx, 0);
    a.argument(ecx, 1);
    a.argument(eax, 2);
    a.raw({0xF0, 0x0F, 0xB1, 0x0A});
    a.set(4, 1);
    a.raw({0x0F, 0xB6, 0xC9});
    a.ret();
    a.function("plain_compare_exchange");                       // the same without lock
    a.argument(edx, 0);
    a.argument(ecx, 1);
    a.argument(eax, 2);
    a.raw({0x0F, 0xB1, 0x0A});
    a.ret();
    a.function("exchange");                                     // (p, v)
    a.argument(ecx, 0);
    a.argument(eax, 1);
    a.raw({0x87, 0x01});
    a.ret();
    a.function("exchange_byte");
    a.argument(ecx, 0);
    a.argument(eax, 1);
    a.raw({0x86, 0x21});                                        // with ah
    a.ret();
    a.function("exchange8");                                    // (p, expected low, expected high, new low, new high): ZF
    a.push(ebx);
    a.push(esi);
    a.mov(esi, mem(esp, 12));
    a.mov(eax, mem(esp, 16));
    a.mov(edx, mem(esp, 20));
    a.mov(ebx, mem(esp, 24));
    a.mov(ecx, mem(esp, 28));
    a.raw({0xF0, 0x0F, 0xC7, 0x0E});
    a.raw({0x0F, 0x94, 0xC1});                                  // setz cl; edx:eax stay for the test
    a.raw({0x0F, 0xB6, 0xC9});
    a.pop(esi);
    a.pop(ebx);
    a.ret();
    a.function("locked_games");                                 // (p): add word, or byte, and, xor, sub, inc, dec, neg, not, bts, btr, btc on 12 bytes
    a.argument(ecx, 0);
    a.mov(eax, imm(0x00000105));
    a.raw({0xF0, 0x01, 0x01});                                  // lock add [ecx], eax
    a.raw({0x66, 0xF0, 0x81, 0x41, 0x02, 0x34, 0x12});          // lock add word [ecx + 2], 0x1234
    a.raw({0xF0, 0x80, 0x49, 0x04, 0x81});                      // lock or byte [ecx + 4], 0x81
    a.raw({0xF0, 0x83, 0x61, 0x04, 0xFE});                      // lock and dword [ecx + 4], -2
    a.raw({0xF0, 0x30, 0x41, 0x05});                            // lock xor [ecx + 5], al
    a.raw({0xF9, 0xF0, 0x83, 0x51, 0x04, 0x00});                // stc; lock adc dword [ecx + 4], 0
    a.raw({0xF0, 0x29, 0x41, 0x08});                            // lock sub [ecx + 8], eax
    a.raw({0xF9, 0xF0, 0x19, 0x41, 0x08});                      // stc; lock sbb [ecx + 8], eax
    a.raw({0xF0, 0xFF, 0x41, 0x08});                            // lock inc
    a.raw({0xF0, 0xFE, 0x49, 0x08});                            // lock dec byte
    a.raw({0xF0, 0xF7, 0x59, 0x08});                            // lock neg
    a.raw({0xF0, 0xF7, 0x51, 0x08});                            // lock not
    a.mov(eax, imm(65));
    a.raw({0xF0, 0x0F, 0xAB, 0x01});                            // lock bts [ecx], eax: bit 1 of the third word
    a.raw({0xF0, 0x0F, 0xBA, 0x71, 0x08, 0x00});                // lock btr dword [ecx + 8], 0
    a.raw({0xF0, 0x0F, 0xBA, 0x79, 0x08, 0x1F});                // lock btc dword [ecx + 8], 31
    a.set(2, 0);
    a.raw({0x0F, 0xB6, 0xC0});                                  // its bit before
    a.ret();
    a.function("xadd_registers");                               // (a, b): a + b in eax, a in edx
    a.argument(eax, 0);
    a.argument(edx, 1);
    a.raw({0x0F, 0xC1, 0xD0});                                  // xadd eax, edx
    a.ret();
    a.function("xadd_itself");
    a.argument(eax, 0);
    a.raw({0x0F, 0xC1, 0xC0});
    a.ret();
    a.function("spin_lock");                                    // (p): takes the lock, or gives up after 3 rounds: rounds left
    a.argument(edx, 0);
    a.push(ebx);
    a.mov(ebx, imm(3));
    a.label("spin_lock.next");
    a.mov(ecx, imm(1));
    a.zero(eax);
    a.raw({0xF0, 0x0F, 0xB1, 0x0A});
    a.jcc(4, "spin_lock.got");
    a.raw({0xF3, 0x90});                                        // pause
    a.op(ZYDIS_MNEMONIC_DEC, {ebx});
    a.jcc(5, "spin_lock.next");
    a.label("spin_lock.got");
    a.mov(eax, ebx);
    a.pop(ebx);
    a.ret();
}
}  // namespace integer_test
