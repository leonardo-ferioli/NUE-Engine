// Writes the guest of the known answers: one function per instruction of answers.hpp, assembled from its text.
#include "asm/assemble.hpp"
#include "conformance/cell/answers.hpp"
#include "guest_asm.hpp"
#include "nue_legacy/ppc/program.hpp"

#include <cstdio>
#include <set>

int main(int argc, char** argv) {
    using namespace nue::legacy::ppc;
    using namespace nue::legacy::ppc::test;
    if (argc != 2) return 2;
    Code c(Cpu::Cell, 0x10000);
    std::set<std::string> texts;
    std::string error;
    for (const Answer& a : cell_answers()) {
        if (!texts.insert(a.text).second) continue;
        uint32_t word = 0;
        if (!tool::assemble(a.text, c.here(), word, &error)) return std::fprintf(stderr, "%s\n", error.c_str()), 1;
        c.function("", {raw(word), blr()});                             // in the order of the first time a text turns up
    }
    if (save(c.program(0x10000), std::filesystem::path(argv[1]) / "program", &error)) return 0;
    std::fprintf(stderr, "%s\n", error.c_str());
    return 1;
}
