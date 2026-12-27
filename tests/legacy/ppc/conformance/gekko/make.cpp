// Writes the guest: `landing`, and one function for each word of words.hpp.
#include "conformance/gekko/words.hpp"
#include "guest_asm.hpp"
#include "nue_legacy/ppc/program.hpp"

#include <cstdio>

int main(int argc, char** argv) {
    using namespace nue::legacy::ppc;
    using namespace nue::legacy::ppc::test;
    if (argc != 2) return 2;
    Code c(Cpu::Gekko, kLanding);
    c.function("landing", {i(Op::addi, 4, 4, 1), blr()});
    const GekkoWords list;
    for (size_t n = 0; n < list.words.size(); ++n) {
        c.skip_to(word_function(n));
        c.function("", {raw(list.words[n]), i(Op::addi, 3, 3, 1), blr()});
    }
    std::string error;
    if (save(c.program(kLanding), std::filesystem::path(argv[1]) / "program", &error)) return 0;
    std::fprintf(stderr, "%s\n", error.c_str());
    return 1;
}
