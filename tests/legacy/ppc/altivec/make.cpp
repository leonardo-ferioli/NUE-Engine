// Writes the guest of the vector tests: one function for each instruction of list.hpp, and those of modes.cpp.
#include "altivec/list.hpp"
#include "guest_asm.hpp"
#include "nue_legacy/ppc/program.hpp"

#include <cstdio>

int main(int argc, char** argv) {
    using namespace nue::legacy::ppc;
    using namespace nue::legacy::ppc::test;
    if (argc != 2) return 2;
    Code c(Cpu::Cell, kVectorCode);
    for (const uint32_t word : vector_words()) c.function("", {raw(word), blr()});
    const auto vector = [](int to) { return i(Op::vaddfp, to, 4, 5); };
    const auto scalar = [](int to) { return i(Op::fadd, to, 1, 2); };
    const auto round = [](int mode) { return i(Op::mtfsfi, 7, mode); };
    const auto save_lr = i(Op::mfspr, 0, 8), restore_lr = i(Op::mtspr, 8, 0);
    c.function("in_turn", {vector(3), scalar(3), vector(6), scalar(4), blr()});
    c.function("vector_last", {vector(3), blr()});
    c.function("scalar_only", {scalar(3), blr()});
    c.function("modes_in_a_row", {round(1), vector(3), round(2), vector(6), scalar(3), round(3), scalar(4), vector(7), round(0), blr()});
    c.function("other_mode", {round(2), vector(7), blr()});
    c.function("across_a_call", {save_lr, vector(3), bl("other_mode"), vector(6), scalar(3), restore_lr, blr()});
    c.function("vscr_on_off", {i(Op::mtvscr, 10), i(Op::mfvscr, 8), vector(3), i(Op::mtvscr, 11), vector(6), i(Op::mfvscr, 7), scalar(3), blr()});
    c.function("sat", {i(Op::mfvscr, 6), i(Op::vaddsbs, 3, 4, 5), i(Op::mfvscr, 7), i(Op::vaddsbs, 3, 4, 4), i(Op::vaddsbs, 3, 6, 6), i(Op::mfvscr, 8), i(Op::mtvscr, 6), i(Op::mfvscr, 9), blr()});
    std::string error;
    if (save(c.program(kVectorCode), std::filesystem::path(argv[1]) / "program", &error)) return 0;
    std::fprintf(stderr, "%s\n", error.c_str());
    return 1;
}
