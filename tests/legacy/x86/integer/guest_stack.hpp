// Code that moves or makes return addresses, and the instructions of frames.
#pragma once
#include "guest.hpp"

namespace integer_test {
inline void add_stack(Guest& a) {
    a.function("probe");                                        // eax bytes for the caller, as _alloca_probe: the return address moves with esp
    a.push(ecx);
    a.lea(ecx, mem(esp, 8));
    a.sub(ecx, eax);
    a.mov(eax, esp);
    a.mov(esp, ecx);
    a.mov(ecx, mem(eax));
    a.mov(eax, mem(eax, 4));
    a.push(eax);
    a.ret();
    a.function("allocates");                                    // (n): what the probe took from the stack; ecx comes back
    a.push(ebp);
    a.mov(ebp, esp);
    a.mov(ecx, imm(0x1234));
    a.mov(eax, mem(ebp, 8));
    a.call("probe");
    a.mov(eax, ebp);
    a.sub(eax, esp);
    a.add(eax, ecx);
    a.mov(esp, ebp);
    a.pop(ebp);
    a.ret();

    a.function("prologue");                                     // [esp + 4]: bytes of locals. Makes the caller's frame, as __SEH_prolog
    a.mov(eax, mem(esp, 4));
    a.mov(mem(esp, 4), ebp);
    a.lea(ebp, mem(esp, 4));
    a.mov(ecx, mem(esp));
    a.sub(esp, eax);
    a.push(ecx);
    a.ret();
    a.function("epilogue");                                     // and takes it away again
    a.pop(ecx);
    a.op(ZYDIS_MNEMONIC_LEAVE);
    a.push(ecx);
    a.ret();
    a.function("framed");                                       // (v): v * 2, through a local
    a.push(uint32_t(0x20));
    a.call("prologue");
    a.mov(eax, mem(ebp, 8));
    a.mov(mem(ebp, -8), eax);
    a.zero(eax);
    a.add(eax, mem(ebp, -8));
    a.add(eax, mem(ebp, -8));
    a.call("epilogue");
    a.ret();

    a.function("own_address");                                  // call $+5; pop eax
    a.raw({0xE8, 0, 0, 0, 0});
    a.label("own_address.behind");
    a.pop(eax);
    a.ret();
    a.function("plus_100");                                     // (v)
    a.argument(eax, 0);
    a.add(eax, imm(100));
    a.ret();
    a.function("jump_by_ret");                                  // (v): push plus_100; ret
    a.push_label("plus_100");
    a.ret();
    a.function("second");                                       // (a, b): b
    a.argument(eax, 1);
    a.ret();
    a.function("jump_by_register");                             // (function, v): push eax; ret
    a.argument(eax, 0);
    a.push(eax);
    a.ret();
    a.function("jump_and_pop");                                 // (v) with 8 bytes more: push 7; push 8; push plus_100; ret 8
    a.push(uint32_t(7));
    a.push(uint32_t(8));
    a.push_label("plus_100");
    a.ret(8);

    a.function("push_forms");                                   // push esp; push [esp + n]; pop [esp]; a word; a byte with its sign
    a.push(ebx);
    a.zero(ebx);
    a.mov(ecx, esp);
    a.push(esp);
    a.pop(eax);
    a.cmp(eax, ecx);
    a.raw({0x0F, 0x94, 0xC3});                                  // sete bl
    a.push(uint32_t(5));
    a.push(uint32_t(6));
    a.push(mem(esp, 4));
    a.pop(eax);                                                 // 5
    a.raw({0x8D, 0x5C, 0xC3, 0x10});                            // lea ebx, [ebx + eax * 8 + 0x10]: 1 + 40 + 16
    a.raw({0x8F, 0x04, 0x24});                                  // pop [esp]: the 6, where the 5 was
    a.pop(eax);
    a.lea(ebx, mem_index(ebx, eax, 4));                         // + 24
    a.raw({0x6A, 0xFE});                                        // push -2
    a.pop(eax);
    a.add(ebx, eax);                                            // - 2
    a.mov(eax, imm(0x00030000));
    a.raw({0x66, 0x50, 0x66, 0x6A, 0xFF});                      // push ax; push word -1
    a.pop(eax);                                                 // 0x0000FFFF
    a.lea(eax, mem_index(ebx, eax, 1));
    a.pop(ebx);
    a.ret();
    a.function("push_all");                                     // (p): eax to edi pushed, changed and taken back; the image goes to p. ebx, esi, edi, ebp come back
    a.argument(eax, 0);
    a.raw({0x60});
    a.mov(ecx, eax);
    for (int n = 0; n < 8; ++n) { a.mov(edx, mem(esp, 4 * n)); a.mov(mem(ecx, 4 * n), edx); }
    a.mov(ebx, imm(1)); a.mov(esi, imm(2)); a.mov(edi, imm(3)); a.mov(ebp, imm(4)); a.mov(eax, imm(5));
    a.raw({0x61, 0xC3});
    a.function("enters");                                       // (v): enter 16, 0; [ebp - 16] is the lowest local; leave
    a.raw({0xC8, 0x10, 0x00, 0x00});
    a.mov(eax, mem(ebp, 8));
    a.mov(mem(ebp, -16), eax);
    a.pop(eax);                                                 // it lies at esp
    a.op(ZYDIS_MNEMONIC_LEAVE);
    a.ret();
    a.function("flags_through_the_stack");                      // (v): popfd of v, then pushfd
    a.push(mem(esp, 4));
    a.raw({0x9D, 0x9C});
    a.pop(eax);
    a.raw({0xFC});                                              // cld: DF is clear between functions
    a.ret();
}
}  // namespace integer_test
