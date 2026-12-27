// Writes and recompiles the guest of marked.cpp. It tells the recompiler by hand what others find out: which stores go to the pipe, which immediates are relocated.
#include "guest_asm.hpp"
#include "memory/marked.hpp"
#include "recomp/unit.hpp"

#include <cstdio>
#include <map>

using namespace nue::legacy::ppc;
using namespace nue::legacy::ppc::test;

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    // r3 or f3 is the value; r4 is 0xCC010000, r5 is -0x8000: the pipe is at 0xCC008000
    const std::map<uint32_t, std::vector<Word>> functions = {
        {kStb, {i(Op::stb, 3, -0x8000, 4), blr()}},
        {kSth, {i(Op::sth, 3, -0x8000, 4), blr()}},
        {kStw, {i(Op::stw, 3, -0x8000, 4), blr()}},
        {kStfs, {i(Op::stfs, 3, -0x8000, 4), blr()}},
        {kStfd, {i(Op::stfd, 3, -0x8000, 4), blr()}},
        {kStwu, {i(Op::stwu, 3, -0x8000, 4), blr()}},
        {kStwx, {i(Op::stwx, 3, 4, 5), blr()}},
        {kStwux, {i(Op::stwux, 3, 4, 5), blr()}},
        {kSthbrx, {i(Op::sthbrx, 3, 4, 5), blr()}},
        {kStwbrx, {i(Op::stwbrx, 3, 4, 5), blr()}},
        {kStfiwx, {i(Op::stfiwx, 3, 4, 5), blr()}},
        {kStmw, {i(Op::stmw, 30, -0x8000, 4), blr()}},
        {kStswi, {i(Op::stswi, 30, 4, 11), blr()}},
        {kStswx, {i(Op::stswx, 30, 4, 5), blr()}},
        {kVertex, {i(Op::stfs, 1, -0x8000, 4), i(Op::stfs, 2, -0x8000, 4), i(Op::stfs, 3, -0x8000, 4), i(Op::stw, 3, -0x8000, 4), blr()}},
        // relocated, all to section 2 + kRelocatedOffset
        {kReadRelocated, {lis(6, 0), i(Op::lwz, 3, 0, 6), lis(7, 0), i(Op::addi, 7, 7, 0), i(Op::lhz, 8, 2, 7), blr()}},
        {kWriteRelocated, {lis(6, 0), i(Op::stw, 3, 0, 6), i(Op::stwu, 3, 0, 6), blr()}},
        {kLogicRelocated, {i(Op::addis, 3, 0, 0), i(Op::ori, 3, 3, 0), i(Op::oris, 4, 4, 0), i(Op::andi_rc, 5, 5, 0), i(Op::cmpli, 7, 0, 3, 0), i(Op::xoris, 8, 8, 0), blr()}},
    };
    Code c(Cpu::Gekko, kMarkedCode);
    for (uint32_t m = 0; m < kMarkedCount; ++m) {
        std::vector<Word> words = functions.at(m);
        words.resize(kMarkedStep / 4, raw(0x60000000));
        c.function("", words);
    }
    const std::filesystem::path folder = argv[1];
    std::string error;
    tool::Unit u;
    u.options.program = folder / "program";
    u.options.out = folder / "code";
    if (!save(c.program(kMarkedCode), u.options.program, &error) || !tool::open_program(u, &error)) return std::fprintf(stderr, "%s\n", error.c_str()), 1;
    tool::find_functions(u);

    u.pipe_stores.clear();
    for (uint32_t at = kMarkedCode; at < marked_function(kReadRelocated); at += 4) if (tool::info(u.insn(at).op).name[0] == 's') u.pipe_stores.insert(at);
    static const auto target = [](uint32_t type) { Target t; t.target = kRelocatedOffset; t.target_section = 2; t.type = type; return t; };
    static const Target low = target(4), high = target(5), high_adjusted = target(6);                     // R_PPC_ADDR16_LO, _HI, _HA
    const auto relocate = [&](Marked m, uint32_t word, const Target& t) { u.immediates[marked_function(m) + word * 4] = &t; };
    relocate(kReadRelocated, 0, high_adjusted);
    relocate(kReadRelocated, 1, low);
    relocate(kReadRelocated, 2, high_adjusted);
    relocate(kReadRelocated, 3, low);
    relocate(kWriteRelocated, 0, high_adjusted);
    relocate(kWriteRelocated, 1, low);
    relocate(kWriteRelocated, 2, low);
    relocate(kLogicRelocated, 0, high);
    relocate(kLogicRelocated, 1, low);
    relocate(kLogicRelocated, 2, high);
    relocate(kLogicRelocated, 3, low);
    relocate(kLogicRelocated, 4, low);
    relocate(kLogicRelocated, 5, high);
    if (!tool::write_files(u, &error)) return std::fprintf(stderr, "%s\n", error.c_str()), 1;
    for (const std::string& p : u.problems) std::fprintf(stderr, "%s\n", p.c_str());
    return u.problems.empty() ? 0 : 1;
}
