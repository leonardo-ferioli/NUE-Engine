// Jumps, loops, calls and the stack as programs. Every distance is relative, so a program is the same wherever the driver puts it.
#include "forms.hpp"

#include "legacy/x86/asm.hpp"

namespace insn {
namespace {
using namespace x86_test;

Case plain() {
    Case how;
    how.hold[4] = Hold::Stack;
    how.flags = 0x8D5;
    return how;
}

// A program with functions of its own behind it. begin(), the code, end(), and for each function function(), its code.
struct Calls {
    Asm a{0};
    Case how = plain();
    std::vector<Inner> functions;
    uint32_t exit = 0;

    void end() { exit = a.here(); a.raw({0x90, 0xC3}); close(); }
    void function(const char* name) { a.label(name); functions.push_back({a.here(), 0}); }
    void close() {                                                      // five free bytes and more, and the next function at a multiple of 16
        if (!functions.empty()) functions.back().size = a.here() - functions.back().offset;
        a.raw({0xCC, 0xCC, 0xCC, 0xCC});
        a.align(16);
    }
    void add(Forms& forms) { const std::vector<uint8_t> code = a.finish(); forms.add(code, exit, how, functions); }
};

void add_jumps(Forms& forms) {
    const Bytes over{0xBE, 0x78, 0x56, 0x34, 0x12};                       // mov esi, n: five bytes
    for (unsigned c = 0; c < 16; ++c) {
        forms.add(Bytes{uint8_t(0x70 | c), 0x05} + over, plain());
        forms.add(Bytes{0x0F, uint8_t(0x80 | c), 0x05, 0, 0, 0} + over, plain());
    }
    forms.add(Bytes{0xEB, 0x05} + over, plain());
    forms.add(Bytes{0xE9, 0x05, 0, 0, 0} + over, plain());
    forms.add(Bytes{0xEB, 0x00} + over, plain());
    for (const uint8_t op : {0xE0, 0xE1, 0xE2, 0xE3}) {                    // loopne loope loop jecxz, counting in ecx and in cx
        Case how = plain();
        how.hold[1] = Hold::Turns;
        forms.add(Bytes{op, 0x05} + over, how);
        forms.add(Bytes{0x67, op, 0x05} + over, how);
    }
}

void add_loops(Forms& forms) {
    const auto loop = [&](const Bytes& body) {
        Case how = plain();
        how.hold[1] = Hold::Loops;
        how.flags = 0x8D5;
        forms.add(body, how);
    };
    loop({0x01, 0xC8, 0xE2, 0xFC});                                        // add eax, ecx; loop
    loop({0x11, 0xD0, 0x11, 0xC2, 0x49, 0x75, 0xF9});                      // adc eax, edx; adc edx, eax; dec ecx; jnz: CF goes round
    loop({0x3B, 0xC1, 0x8D, 0x40, 0x01, 0xE1, 0xF9});                      // cmp eax, ecx; lea eax, [eax + 1]; loope
    loop({0xA8, 0x04, 0xD1, 0xC8, 0xE0, 0xFA});                            // test al, 4; ror eax, 1; loopne. AF stays open
    forms.all.back().how.flags = 0x8D5 & ~0x10u;
    loop({0x83, 0xE9, 0x01, 0x72, 0x04, 0x03, 0xC1, 0xEB, 0xF7});          // sub ecx, 1; jb out; add eax, ecx; jmp
    loop({0xD1, 0xE8, 0xD1, 0xDA, 0x49, 0x79, 0xF9});                      // shr eax, 1; rcr edx, 1; dec ecx; jns
    loop({0x50, 0xE2, 0xFD, 0x59, 0x5A});                                  // push eax, ecx times
}

void add_calls(Forms& forms) {
    {
        Calls c;                                                          // the return address is where the program says, and the callee sees it
        c.a.push(eax);
        c.a.call("inner");
        c.a.op(ZYDIS_MNEMONIC_ADD, {eax, imm(3)});
        c.end();
        c.function("inner");
        c.a.op(ZYDIS_MNEMONIC_MOV, {ebx, mem(esp)});
        c.a.op(ZYDIS_MNEMONIC_MOV, {edx, mem(esp, 4)});
        c.a.op(ZYDIS_MNEMONIC_XOR, {eax, edx});
        c.a.ret(4);
        c.close();
        c.add(forms);
    }
    {
        Calls c;                                                          // flags go in, and other flags come out
        c.a.op(ZYDIS_MNEMONIC_CMP, {eax, ecx});
        c.a.call("inner");
        c.a.op(ZYDIS_MNEMONIC_ADC, {edx, imm(0)});
        c.end();
        c.function("inner");
        c.a.jcc(0x2, "below");
        c.a.op(ZYDIS_MNEMONIC_SUB, {ebx, esi});
        c.a.ret();
        c.a.label("below");
        c.a.op(ZYDIS_MNEMONIC_ADD, {ebx, esi});
        c.a.ret();
        c.close();
        c.add(forms);
    }
    {
        Calls c;                                                          // three deep, with a frame in the middle
        c.a.push(ebx);
        c.a.push(ecx);
        c.a.call("first");
        c.a.op(ZYDIS_MNEMONIC_LEA, {esp, mem(esp, 8)});
        c.end();
        c.function("first");
        c.a.push(ebp);
        c.a.op(ZYDIS_MNEMONIC_MOV, {ebp, esp});
        c.a.op(ZYDIS_MNEMONIC_SUB, {esp, imm(8)});
        c.a.op(ZYDIS_MNEMONIC_MOV, {eax, mem(ebp, 8)});
        c.a.op(ZYDIS_MNEMONIC_MOV, {mem(ebp, -4), eax});
        c.a.push(mem(ebp, 12));
        c.a.call("second");
        c.a.op(ZYDIS_MNEMONIC_ADD, {eax, mem(ebp, -4)});
        c.a.op(ZYDIS_MNEMONIC_LEAVE);
        c.a.ret();
        c.close();
        c.function("second");
        c.a.op(ZYDIS_MNEMONIC_MOV, {eax, mem(esp, 4)});
        c.a.op(ZYDIS_MNEMONIC_NEG, {eax});
        c.a.ret(4);
        c.close();
        c.add(forms);
    }
    {
        Calls c;                                                          // through a register and through memory, to an address that the program works out
        c.a.raw({0xE8, 0, 0, 0, 0});                                      // call $ + 5
        c.a.label("here");
        c.a.op(ZYDIS_MNEMONIC_POP, {esi});
        c.a.op(ZYDIS_MNEMONIC_ADD, {esi, imm(0x40 - 5)});
        c.a.op(ZYDIS_MNEMONIC_CALL, {esi});
        c.a.push(esi);
        c.a.op(ZYDIS_MNEMONIC_CALL, {mem(esp)});                          // the operand is read before the return address goes there
        c.a.op(ZYDIS_MNEMONIC_POP, {edi});
        c.end();
        while (c.a.here() < 0x40) c.a.raw({0xCC});
        c.function("inner");
        c.a.op(ZYDIS_MNEMONIC_INC, {eax});
        c.a.ret();
        c.close();
        c.add(forms);
    }
}

void add_stack(Forms& forms) {
    const auto stack = [&](const Bytes& code, bool frame = false) {
        Case how = plain();
        if (frame) how.hold[5] = Hold::Pointer;
        forms.add(code, how);
    };
    stack({0xE8, 0, 0, 0, 0, 0x58});                                       // call $ + 5; pop eax
    stack({0x54, 0x58, 0x54, 0x5C});                                       // push esp; pop eax; push esp; pop esp
    stack({0x50, 0x51, 0x87, 0x04, 0x24, 0x8F, 0x04, 0x24, 0x5B});         // push eax; push ecx; xchg eax, [esp]; pop [esp]; pop ebx
    stack({0xFF, 0x74, 0x24, 0x04, 0x8F, 0x44, 0x24, 0x04});               // push [esp + 4]; pop [esp + 4]: one address before esp moves, one after
    stack({0x60, 0xFF, 0x44, 0x24, 0x0C, 0x83, 0x04, 0x24, 0x05, 0x61});   // pushad; inc [the place of esp]; add [the place of edi], 5; popad
    stack({0x66, 0x60, 0x66, 0x61});
    stack({0x66, 0x50, 0x66, 0x51, 0x5A});                                 // push ax; push cx; pop edx
    stack({0x6A, 0x80, 0x66, 0x6A, 0x80, 0x66, 0x58, 0x5A});               // push -128; push word -128; pop ax; pop edx
    stack({0x9C, 0x81, 0x34, 0x24, 0xD5, 0x08, 0x00, 0x00, 0x9D});         // pushfd; xor [esp], all six; popfd
    stack({0xFD, 0x9C, 0xFC, 0x58, 0x9C, 0x5A});                           // std; pushfd; cld; pop eax; pushfd; pop edx
    stack({0xC8, 0x10, 0x00, 0x00, 0x89, 0x45, 0xF8, 0xC9});               // enter 16, 0; mov [ebp - 8], eax; leave
    stack({0xC8, 0x08, 0x00, 0x03, 0x8B, 0x45, 0xFC, 0xC9}, true);         // enter 8, 3: the frames outside this one
    stack({0x55, 0x8B, 0xEC, 0x83, 0xE4, 0xF0, 0x83, 0xEC, 0x20, 0x89, 0x1C, 0x24, 0x8B, 0xE5, 0x5D});      // a frame at a multiple of 16
    stack({0x94, 0x94});                                                  // xchg esp, eax, and back
}

}  // namespace

void add_control(Forms& forms) {
    add_jumps(forms);
    add_loops(forms);
    add_calls(forms);
    add_stack(forms);
}

}  // namespace insn
