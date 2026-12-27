// Writes the guest: one function per instruction of instructions.hpp.
#include "asm/assemble.hpp"
#include "conformance/decaf/instructions.hpp"
#include "guest_asm.hpp"
#include "nue_legacy/ppc/program.hpp"

#include <cstdio>

int main(int argc, char** argv) {
    using namespace nue::legacy::ppc;
    using namespace nue::legacy::ppc::test;
    if (argc != 2) return 2;
    Code c(Cpu::Espresso, 0x02000000);
    std::string error;
    for (const std::string& line : recorded_instructions()) {
        uint32_t word = 0;
        if (!tool::assemble(line, c.here(), word, &error)) return std::fprintf(stderr, "%s\n", error.c_str()), 1;
        c.function("", {raw(word), blr()});
    }
    if (save(c.program(0x02000000), std::filesystem::path(argv[1]) / "program", &error)) return 0;
    std::fprintf(stderr, "%s\n", error.c_str());
    return 1;
}
