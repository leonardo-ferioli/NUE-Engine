// A guest of MMX and SSE code: a function for each form of each instruction of instructions.hpp, and the programs of programs.hpp.
#include "legacy/x86/asm.hpp"
#include "nue_legacy/x86/program.hpp"

#include "instructions.hpp"
#include "layout.hpp"
#include "programs.hpp"

#include <cstdio>

using namespace x86_test;
using namespace simd_guest;

namespace {

Asm a(kCode);
std::vector<std::string> names;
void begin(const std::string& name) { a.align(16); a.label(name); names.push_back(name); }

// void f(void* d, const void* s): registers 0 = *d, registers 1 = *s; the instruction; *d = the result.
void one(const simd_test::Instruction& i, bool memory) {
    begin((memory ? "memory_" : "register_") + std::string(i.name));
    a.op(ZYDIS_MNEMONIC_MOV, {edx, mem(esp, 4)});
    a.op(ZYDIS_MNEMONIC_MOV, {ecx, mem(esp, 8)});
    a.op(ZYDIS_MNEMONIC_MOVQ, {mm(0), mem(edx, 0, 8)});
    a.op(ZYDIS_MNEMONIC_MOVUPS, {xmm(0), mem(edx, 0, 16)});
    if (!memory) {
        a.op(ZYDIS_MNEMONIC_MOVQ, {mm(1), mem(ecx, 0, 8)});
        a.op(ZYDIS_MNEMONIC_MOVUPS, {xmm(1), mem(ecx, 0, 16)});
        a.op(ZYDIS_MNEMONIC_MOV, {ecx, mem(ecx)});
    }
    for (const int b : i.opcode) a.raw({b});
    a.raw({memory ? 0x01 : 0xC1, i.last});
    switch (i.result) {
    case simd_test::Mm: a.op(ZYDIS_MNEMONIC_MOVQ, {mem(edx, 0, 8), mm(0)}); break;
    case simd_test::Xmm: a.op(ZYDIS_MNEMONIC_MOVUPS, {mem(edx, 0, 16), xmm(0)}); break;
    case simd_test::Eax: a.op(ZYDIS_MNEMONIC_MOV, {mem(edx), eax}); break;
    }
    a.op(ZYDIS_MNEMONIC_EMMS);
    a.ret();
}

// void f(uint64_t* d): the eight shifts by each count, all on register 5.
void shifts() {
    for (const simd_test::Shift& s : simd_test::kShifts) {
        begin("shift_" + std::string(s.name));
        a.op(ZYDIS_MNEMONIC_MOV, {edx, mem(esp, 4)});
        int offset = 0;
        for (const int count : simd_test::kCounts) {
            a.op(ZYDIS_MNEMONIC_MOVQ, {mm(5), mem(edx, 0, 8)});
            a.raw({0x0F, s.opcode, 0xC0 | s.digit << 3 | 5, count});
            a.op(ZYDIS_MNEMONIC_MOVQ, {mem(edx, offset += 8, 8), mm(5)});
        }
        a.op(ZYDIS_MNEMONIC_EMMS);
        a.ret();
    }
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    for (const simd_test::Instruction& i : simd_test::instructions()) {
        if (i.forms != simd_test::Memory) one(i, false);
        if (i.forms != simd_test::Register) one(i, true);
    }
    shifts();
    programs(a, begin);
    a.align(16);
    a.label("main");
    for (const std::string& name : names) a.call(name);                      // so that they are found; never run
    a.ret();

    nue::legacy::x86::Program p;
    p.name = "guest";
    p.entry = a.at("main");
    p.sections.push_back({".text", a.base, uint32_t(a.finish().size()), true, false, a.out});
    if (a.here() > kData) return std::fprintf(stderr, "the code runs into the data\n"), 1;
    std::vector<uint8_t> data(0x50);
    const auto put = [&](uint32_t address, uint32_t v) { std::memcpy(&data[address - kData], &v, 4); };
    put(kMxcsrDefault, 0x1F80);
    for (uint32_t n = 0; n < 4; ++n) { put(kSignMask + 4 * n, 0x80000000); put(kOnes + 4 * n, 0x3F800000); }
    p.sections.push_back({".data", kData, kDataBytes, false, true, data});
    std::string error;
    if (!save(p, std::string(argv[1]) + "/program", &error)) return std::fprintf(stderr, "%s\n", error.c_str()), 1;
    std::FILE* file = std::fopen((std::string(argv[1]) + "/labels.txt").c_str(), "w");
    if (!file) return 1;
    for (const auto& [name, address] : a.labels) std::fprintf(file, "%08X %s\n", unsigned(address), name.c_str());
    std::fclose(file);
    return 0;
}
