// The first guest: what every other part of the family builds on. Stack and conventions, flags across instructions, partial registers, calls through pointers, tail calls,
// a thread block, a call of the host.
#include "legacy/x86/asm.hpp"
#include "nue_legacy/x86/program.hpp"

#include <cstdio>

using namespace x86_test;

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    nue::legacy::x86::Program p;
    p.name = "guest";
    Asm a(0x11000);
    // uint32_t sum(uint32_t a, uint32_t b), cdecl; the same as stdcall
    a.label("sum");
    a.op(ZYDIS_MNEMONIC_MOV, {eax, mem(esp, 4)});
    a.op(ZYDIS_MNEMONIC_ADD, {eax, mem(esp, 8)});
    a.ret();
    a.align(16);
    a.label("sum_stdcall");
    a.push(ebp);
    a.op(ZYDIS_MNEMONIC_MOV, {ebp, esp});
    a.op(ZYDIS_MNEMONIC_MOV, {eax, mem(ebp, 8)});
    a.op(ZYDIS_MNEMONIC_ADD, {eax, mem(ebp, 12)});
    a.op(ZYDIS_MNEMONIC_LEAVE);
    a.ret(8);
    a.align(16);
    // uint32_t total(const uint32_t* v, uint32_t n, uint32_t (__stdcall* add)(uint32_t, uint32_t)): registers live across a call through a pointer
    a.label("total");
    a.push(ebx); a.push(esi); a.push(edi);
    a.op(ZYDIS_MNEMONIC_MOV, {esi, mem(esp, 16)});
    a.op(ZYDIS_MNEMONIC_MOV, {edi, mem(esp, 20)});
    a.op(ZYDIS_MNEMONIC_XOR, {ebx, ebx});
    a.op(ZYDIS_MNEMONIC_TEST, {edi, edi});
    a.jcc(4, "total_end");
    a.label("total_next");
    a.push(ebx);
    a.push(mem(esi));
    a.op(ZYDIS_MNEMONIC_CALL, {mem(esp, 32)});
    a.op(ZYDIS_MNEMONIC_MOV, {ebx, eax});
    a.op(ZYDIS_MNEMONIC_ADD, {esi, imm(4)});
    a.op(ZYDIS_MNEMONIC_DEC, {edi});
    a.jcc(5, "total_next");
    a.label("total_end");
    a.op(ZYDIS_MNEMONIC_MOV, {eax, ebx});
    a.op(ZYDIS_MNEMONIC_POP, {edi}); a.op(ZYDIS_MNEMONIC_POP, {esi}); a.op(ZYDIS_MNEMONIC_POP, {ebx});
    a.ret();
    a.align(16);
    // uint64_t add64(uint64_t a, uint64_t b): the carry lives through an inc, which does not touch it
    a.label("add64");
    a.op(ZYDIS_MNEMONIC_MOV, {eax, mem(esp, 4)});
    a.op(ZYDIS_MNEMONIC_MOV, {edx, mem(esp, 8)});
    a.op(ZYDIS_MNEMONIC_ADD, {eax, mem(esp, 12)});
    a.op(ZYDIS_MNEMONIC_INC, {ecx});
    a.op(ZYDIS_MNEMONIC_ADC, {edx, mem(esp, 16)});
    a.ret();
    a.align(16);
    // uint32_t signs(int32_t v): ah and al apart, setcc, movsx, cmovcc: v < 0 ? 0xFFFFFF80 : 0x7F00 | (v == 0)
    a.label("signs");
    a.op(ZYDIS_MNEMONIC_MOV, {ecx, mem(esp, 4)});
    a.op(ZYDIS_MNEMONIC_XOR, {eax, eax});
    a.op(ZYDIS_MNEMONIC_TEST, {ecx, ecx});
    a.raw({0x0F, 0x94, 0xC0});                                                              // sete al
    a.op(ZYDIS_MNEMONIC_MOV, {ah, imm(0x7F)});
    a.op(ZYDIS_MNEMONIC_MOV, {dl, imm(0x80)});
    a.op(ZYDIS_MNEMONIC_MOVSX, {edx, dl});
    a.op(ZYDIS_MNEMONIC_CMP, {ecx, imm(0)});
    a.op(ZYDIS_MNEMONIC_CMOVL, {eax, edx});
    a.ret();
    a.align(16);
    // a tail call into another function, and one through a pointer
    a.label("tail");
    a.op(ZYDIS_MNEMONIC_CMP, {mem(esp, 12), imm(0)});
    a.jcc(5, "sum");
    a.op(ZYDIS_MNEMONIC_JMP, {mem(esp, 16)});
    a.align(16);
    // uint32_t block(): fs:[0x28] through the thread block, then a push and pop of the exception chain
    a.label("block");
    a.raw({0x64, 0xA1}); a.word(0x28);                                                      // mov eax, fs:[0x28]
    a.raw({0x64, 0xFF, 0x35}); a.word(0);                                                   // push dword ptr fs:[0]
    a.raw({0x64, 0x89, 0x25}); a.word(0);                                                   // mov fs:[0], esp
    a.raw({0x64, 0x8F, 0x05}); a.word(0);                                                   // pop dword ptr fs:[0]
    a.ret();
    a.align(16);
    // uint32_t host(uint32_t v): twice(v) of the host, through an import slot, plus one
    a.label("host");
    a.push(mem(esp, 4));
    a.call_slot(0x12000);
    a.op(ZYDIS_MNEMONIC_INC, {eax});
    a.ret();
    a.align(16);
    a.label("main");
    for (const char* name : {"sum", "sum_stdcall", "total", "add64", "signs", "tail", "block", "host"}) a.call(name);      // so that they are found; never run
    a.ret();
    p.entry = a.at("main");
    p.sections.push_back({".text", a.base, uint32_t(a.finish().size()), true, false, a.out});
    p.sections.push_back({".data", 0x12000, 0x1000, false, true, {0, 0, 0, 0}});
    p.imports.push_back({0x12000, "test:twice", false, true});
    std::string error;
    if (!save(p, std::string(argv[1]) + "/program", &error)) return std::fprintf(stderr, "%s\n", error.c_str()), 1;
    std::FILE* names = std::fopen((std::string(argv[1]) + "/labels.txt").c_str(), "w");
    if (!names) return 1;
    for (const auto& [name, address] : a.labels) std::fprintf(names, "%08X %s\n", unsigned(address), name.c_str());
    std::fclose(names);
    return 0;
}
