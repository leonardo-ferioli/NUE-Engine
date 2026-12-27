// What a title in ring 0 does besides computing: processor identification, time, ports, interrupts, services of the debugger, privileged instructions.
#pragma once
#include "guest.hpp"

namespace integer_test {
inline void add_system(Guest& a) {
    a.function("identify");                                     // (leaf): edx of cpuid
    a.push(ebx);
    a.mov(eax, mem(esp, 8));
    a.raw({0x0F, 0xA2});
    a.mov(eax, edx);
    a.pop(ebx);
    a.ret();
    a.function("elapsed");                                      // between two rdtsc
    a.push(ebx);
    a.raw({0x0F, 0x31});
    a.mov(ebx, eax);
    a.mov(ecx, edx);
    a.raw({0x0F, 0x31});
    a.sub(eax, ebx);
    a.sbb(edx, ecx);
    a.pop(ebx);
    a.ret();
    a.function("timer");                                        // the power management timer: in eax, dx
    a.mov(edx, imm(0x8008));
    a.raw({0xED});
    a.ret();
    a.function("ports");                                        // in al, 0x61; in ax, dx; out dx, al; out 0x80, eax
    a.mov(edx, imm(0x12340CFC));
    a.mov(eax, imm(0xFFFFFFFF));
    a.raw({0xE4, 0x61, 0xEE});
    a.raw({0x66, 0xED, 0xE7, 0x80});
    a.ret();
    a.function("critical");                                     // (p): pushfd; cli; inc [p]; popfd
    a.argument(eax, 0);
    a.raw({0x9C, 0xFA, 0xFF, 0x00, 0x9D});
    a.ret();
    a.function("enable");                                       // sti: where interrupts come in
    a.raw({0xFB});
    a.ret();
    a.function("disable");
    a.raw({0xFA});
    a.ret();
    a.function("print");                                        // the debugger's service: int 2Dh with an int3 that the kernel skips
    a.mov(eax, imm(1));
    a.argument(ecx, 0);
    a.raw({0xCD, 0x2D, 0xCC});
    a.mov(eax, imm(7));
    a.ret();
    a.function("breakpoint");
    a.raw({0xCC});
    a.align(16);
    a.function("checked_add");                                  // (a, b): into
    a.argument(eax, 0);
    a.add(eax, mem(esp, 8));
    a.raw({0xCE});
    a.ret();
    a.function("bounded");                                      // (index, limits): bound
    a.argument(eax, 0);
    a.argument(ecx, 1);
    a.raw({0x62, 0x01});
    a.ret();
    a.function("control_registers");                            // reads give 0, writes go to the machine
    a.mov(eax, imm(5));
    a.raw({0x0F, 0x20, 0xC0});                                  // mov eax, cr0
    a.raw({0x0F, 0x22, 0xD8});                                  // mov cr3, eax
    a.raw({0x0F, 0x23, 0xF8});                                  // mov dr7, eax
    a.raw({0x0F, 0x09});                                        // wbinvd
    a.raw({0x0F, 0x01, 0x38});                                  // invlpg [eax]
    a.ret();
    a.function("model_register");                               // (number): eax of rdmsr
    a.argument(ecx, 0);
    a.raw({0x0F, 0x32});
    a.ret();
    a.function("tables");                                       // (p): sgdt [p]; sldt [p + 6]; smsw eax
    a.argument(ecx, 0);
    a.raw({0x0F, 0x01, 0x01});
    a.raw({0x0F, 0x00, 0x41, 0x06});
    a.raw({0x0F, 0x01, 0xE0});
    a.ret();
    a.function("undefined");
    a.raw({0x0F, 0x0B});
    a.align(16);
    a.function("waits");                                        // (p): until another writes there
    a.argument(eax, 0);
    a.label("waits.next");
    a.raw({0x83, 0x38, 0x00});                                  // cmp dword ptr [eax], 0
    a.jcc(4, "waits.next");
    a.mov(eax, mem(eax));
    a.ret();
    a.function("hardware_copy");                                // (to, from, n): rep movsd, whatever lies there
    a.push(esi);
    a.push(edi);
    a.mov(edi, mem(esp, 12));
    a.mov(esi, mem(esp, 16));
    a.mov(ecx, mem(esp, 20));
    a.raw({0xF3, 0xA5});
    a.mov(eax, edi);
    a.pop(edi);
    a.pop(esi);
    a.ret();
    a.function("hardware_fill");                                // (to, value, n): rep stosd
    a.push(edi);
    a.mov(edi, mem(esp, 8));
    a.mov(eax, mem(esp, 12));
    a.mov(ecx, mem(esp, 16));
    a.raw({0xF3, 0xAB});
    a.mov(eax, edi);
    a.pop(edi);
    a.ret();
}
}  // namespace integer_test
