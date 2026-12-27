// The guest of nue_test_legacy_x86_analysis_guest: make_guest <folder>. No configuration says anything of it: every table and every function has to be found.
#include "legacy/x86/analysis/pieces.hpp"
#include "nue_legacy/x86/program.hpp"

#include <cstdio>

using namespace analysis_test;

namespace {
constexpr uint32_t kData = 0x30000;
Asm a(0x11000), d(kData);
std::vector<std::string> called;

void begin(const std::string& name) { a.align(16); a.label(name); called.push_back(name); }
void apart(const std::string& name) { a.align(16); a.label(name); }             // nothing calls it by name

void switches() {
    begin("direct");                                                            // (n): 10 to 13, 99
    mov(a, eax, mem(esp, 4));
    compare(a, kEax, 3);
    a.jcc(kAbove, "direct.other");
    jump_table(a, kEax, "direct.table");
    for (uint32_t n = 0; n < 4; ++n) block(a, "d" + std::to_string(n), 10 + n);
    block(a, "direct.other", 99);
    a.align(4);
    words(a, "direct.table", {"d0", "d1", "d2", "d3"});
    a.address("direct");

    for (const bool older : {false, true}) {                                    // (n): 0 to 6 go to three places
        const std::string name = older ? "older" : "levels";
        const uint32_t first = older ? 30 : 20;
        begin(name);
        mov(a, eax, mem(esp, 4));
        compare(a, kEax, 6);
        a.jcc(kAbove, name + ".other");
        if (older) a.raw({0x33, 0xC9, 0x8A, 0x88});                             // xor ecx, ecx; mov cl, [eax + bytes]
        else a.raw({0x0F, 0xB6, 0x88});                                         // movzx ecx, byte ptr [eax + bytes]
        a.address(name + ".bytes");
        jump_table(a, kEcx, name + ".table");
        for (uint32_t n = 0; n < 3; ++n) block(a, name + std::to_string(n), first + n);
        block(a, name + ".other", first + 9);
        a.align(4);
        a.label(name + ".table");
        for (uint32_t n = 0; n < 3; ++n) a.address(name + std::to_string(n));
        a.label(name + ".bytes");
        a.raw({0, 2, 1, 2, 2, 0, 2});
    }

    begin("unwind");                                                            // (n): 40 to 43, from the end of the table
    mov(a, ecx, mem(esp, 4));
    compare(a, kEcx, 4);
    a.jcc(kNotBelow, "unwind.other");
    a.op(ZYDIS_MNEMONIC_NEG, {ecx});
    jump_table(a, kEcx, "unwind.last");
    for (uint32_t n = 0; n < 4; ++n) block(a, "u" + std::to_string(n), 40 + n);
    block(a, "unwind.other", 49);
    a.align(4);
    words(a, "unwind.table", {"u3", "u2", "u1"});
    words(a, "unwind.last", {"u0"});

    begin("tail");                                                              // (n): 50 to 53 by its two low bits; the table has no entry for 0
    mov(a, eax, mem(esp, 4));
    a.raw({0x83, 0xE0, 0x03});                                                  // and eax, 3
    a.jcc(kZero, "t0");
    jump_table(a, kEax, "tail.base");
    a.align(4, 0x90);
    a.label("tail.base");
    a.raw({0x90, 0x90, 0x90, 0x90});
    words(a, "tail.table", {"t1", "t2", "t3"});
    for (uint32_t n = 0; n < 4; ++n) block(a, "t" + std::to_string(n), 50 + n);

    begin("small");                                                             // (n): 60 to 63, 69; the index is negative
    mov(a, ecx, mem(esp, 4));
    a.raw({0x83, 0xE9, 0x04});                                                  // sub ecx, 4
    a.jcc(kBelow, "small.jump");
    block(a, "small.large", 69);
    a.label("small.jump");
    jump_table(a, kEcx, "small.table.end");
    a.align(4, 0x90);
    words(a, "small.table", {"s0", "s1", "s2", "s3"});
    for (uint32_t n = 0; n < 4; ++n) block(a, "s" + std::to_string(n), 60 + n);

    begin("open");                                                              // (n): 70 to 72, and whatever stands behind the table
    mov(a, eax, mem(esp, 4));
    jump_table(a, kEax, "open.table");
    for (uint32_t n = 0; n < 3; ++n) block(a, "o" + std::to_string(n), 70 + n);
    a.align(4);
    words(a, "open.table", {"o0", "o1", "o2"});
    a.word(0);
    a.word(0);

    begin("copy");                                                              // (to, from, n): n & 3 words, by a jump back into a run of movsd; the end of `to`
    a.push(esi);
    a.push(edi);
    mov(a, edi, mem(esp, 12));
    mov(a, esi, mem(esp, 16));
    mov(a, ecx, mem(esp, 20));
    a.raw({0xFC, 0x83, 0xE1, 0x03, 0xF7, 0xD9, 0x81, 0xC1});                    // cld; and ecx, 3; neg ecx; add ecx, imm32
    a.address("copy.end");
    a.raw({0xFF, 0xE1, 0xA5, 0xA5, 0xA5});                                      // jmp ecx; movsd, three times
    a.label("copy.end");
    mov(a, eax, edi);
    a.op(ZYDIS_MNEMONIC_POP, {edi});
    a.op(ZYDIS_MNEMONIC_POP, {esi});
    a.ret();
}

void pointers() {
    begin("handled");                                                           // (n): return handlers[n](n), a jump
    mov(a, eax, mem(esp, 4));
    jump_table(a, kEax, "handlers");
    for (uint32_t n = 0; n < 2; ++n) {
        apart("h" + std::to_string(n));
        mov(a, eax, mem(esp, 4));
        a.op(ZYDIS_MNEMONIC_ADD, {eax, imm(1000 + 1000 * n)});
        a.ret();
    }

    begin("apply");                                                             // (v): run(callback, v)
    a.push(mem(esp, 4));
    a.push_label("callback");
    a.call("run");
    a.op(ZYDIS_MNEMONIC_ADD, {esp, imm(8)});
    a.ret();
    apart("run");
    a.push(mem(esp, 8));
    a.op(ZYDIS_MNEMONIC_CALL, {mem(esp, 8)});
    a.op(ZYDIS_MNEMONIC_ADD, {esp, imm(4)});
    a.ret();
    apart("callback");
    mov(a, eax, mem(esp, 4));
    a.op(ZYDIS_MNEMONIC_ADD, {eax, imm(5)});
    a.ret();

    begin("method");                                                            // (object): object->vtable[1](), thiscall
    mov(a, ecx, mem(esp, 4));
    mov(a, eax, mem(ecx));
    a.op(ZYDIS_MNEMONIC_CALL, {mem(eax, 4)});
    a.ret();
    apart("m0");
    a.op(ZYDIS_MNEMONIC_XOR, {eax, eax});
    a.ret();
    apart("m1");
    mov(a, eax, mem(ecx, 4));
    a.op(ZYDIS_MNEMONIC_ADD, {eax, eax});
    a.ret();

    apart("lost");                                                              // nothing names it
    mov(a, eax, imm(1234));
    a.ret();
}

void ends() {
    begin("checks");                                                            // (n): n, or -1 behind a breakpoint
    mov(a, eax, mem(esp, 4));
    a.op(ZYDIS_MNEMONIC_TEST, {eax, eax});
    a.jcc(kNotZero, "checks.good");
    a.raw({0xCC, 0x83, 0xC8, 0xFF});                                            // int3; or eax, -1
    a.label("checks.good");
    a.ret();

    begin("fails");                                                             // (n): 0, or it ends in the import
    mov(a, eax, mem(esp, 4));
    a.op(ZYDIS_MNEMONIC_TEST, {eax, eax});
    a.jcc(kZero, "fails.good");
    a.push(eax);
    a.call("abort");
    a.raw({0x40, 0xFF, 0xFF, 0xFF});                                            // no code
    a.label("fails.good");
    a.ret();
    apart("abort");
    a.push(mem(esp, 4));
    a.call("leave");
    a.raw({0xFF, 0xFF});
    apart("leave");
    a.push(mem(esp, 4));
    a.call_slot(kData);
}
}  // namespace

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    switches();
    pointers();
    ends();
    a.align(16);
    a.label("main");
    for (const std::string& name : called) a.call(name);                        // so that they are found; never run
    a.ret();
    d.word(0);                                                                  // the slot of the import
    words(d, "handlers", {"h0", "h1"});
    d.word(0);
    words(d, "vtable", {"m0", "m1"});
    d.label("object");
    d.address("vtable");
    d.word(21);
    d.label("space");
    a.labels.insert(d.labels.begin(), d.labels.end());
    d.labels.insert(a.labels.begin(), a.labels.end());

    nue::legacy::x86::Program p;
    p.name = "guest";
    p.entry = a.at("main");
    p.sections.push_back({".text", a.base, uint32_t(a.finish().size()), true, false, a.out});
    p.sections.push_back({".data", d.base, 0x1000, false, true, d.finish()});
    p.imports.push_back({kData, "test:exit", false, false});
    std::string error;
    if (!save(p, std::string(argv[1]) + "/program", &error)) return std::fprintf(stderr, "%s\n", error.c_str()), 1;
    std::FILE* names = std::fopen((std::string(argv[1]) + "/labels.txt").c_str(), "w");
    if (!names) return 1;
    for (const auto& [name, address] : a.labels) std::fprintf(names, "%08X %s\n", unsigned(address), name.c_str());
    std::fclose(names);
    return 0;
}
