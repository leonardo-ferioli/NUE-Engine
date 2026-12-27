// Writes the guest of the memory tests: one function for each instruction of list.hpp, and a loop with a reservation.
#pragma once
#include "guest_asm.hpp"
#include "memory/list.hpp"
#include "nue_legacy/ppc/program.hpp"

#include <cstdio>

inline int write_memory_guest(int argc, char** argv, nue::legacy::ppc::Cpu cpu) {
    using namespace nue::legacy::ppc;
    using namespace nue::legacy::ppc::test;
    if (argc != 2) return 2;
    Code loop(cpu, kIncrement);
    loop.function("increment", {i(Op::lwarx, 3, 0, 4), i(Op::addi, 3, 3, 1), i(Op::stwcx_rc, 3, 0, 4), bne(-3), blr()});
    Code c(cpu, kMemoryCode);
    for (const uint32_t word : memory_words(cpu)) c.function("", {raw(word), blr()});
    Program p = c.program(kMemoryCode);
    const Program first = loop.program(kIncrement);
    p.sections.push_back(first.sections[0]);
    p.sections.back().name = ".init";
    p.functions.push_back(first.functions[0]);
    std::string error;
    if (save(p, std::filesystem::path(argv[1]) / "program", &error)) return 0;
    std::fprintf(stderr, "%s\n", error.c_str());
    return 1;
}
