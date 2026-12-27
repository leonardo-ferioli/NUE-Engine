// Writes the guest of the integer tests: one function for each instruction of list.hpp.
#pragma once
#include "guest_asm.hpp"
#include "integer/list.hpp"
#include "nue_legacy/ppc/program.hpp"

#include <cstdio>

inline int write_integer_guest(int argc, char** argv, nue::legacy::ppc::Cpu cpu) {
    using namespace nue::legacy::ppc;
    using namespace nue::legacy::ppc::test;
    if (argc != 2) return 2;
    Code c(cpu, kIntegerCode);
    for (const uint32_t word : integer_words(cpu)) c.function("", {raw(word), blr()});
    std::string error;
    if (save(c.program(kIntegerCode), std::filesystem::path(argv[1]) / "program", &error)) return 0;
    std::fprintf(stderr, "%s\n", error.c_str());
    return 1;
}
