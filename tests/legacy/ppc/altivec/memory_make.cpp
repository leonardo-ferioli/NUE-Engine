// Writes the guest of the vector memory tests: one function for each access, and ones in which two of them belong together, or do not. r6 is 16 where it is used.
#include "altivec/memory_list.hpp"
#include "guest_asm.hpp"
#include "nue_legacy/ppc/program.hpp"

#include <cstdio>

int main(int argc, char** argv) {
    using namespace nue::legacy::ppc;
    using namespace nue::legacy::ppc::test;
    if (argc != 2) return 2;
    Code c(Cpu::Cell, kVectorMemoryCode);
    for (const uint32_t word : vector_memory_words()) c.function("", {raw(word), blr()});
    c.function("copy", {li(6, 16), i(Op::lvlx, 0, 0, 4), i(Op::lvrx, 13, 4, 6), i(Op::vor, 0, 0, 13), i(Op::stvlx, 0, 0, 5), i(Op::stvrx, 0, 5, 6), blr()});
    c.function("copy_backwards", {li(6, 16), i(Op::lvrxl, 13, 4, 6), i(Op::lvlxl, 0, 0, 4), i(Op::vor, 7, 13, 0), i(Op::stvrxl, 7, 5, 6), i(Op::stvlxl, 7, 0, 5), blr()});
    // Two addresses that nobody promised to be 16 apart.
    c.function("join_any", {i(Op::lvlx, 0, 0, 4), i(Op::lvrx, 1, 0, 5), i(Op::vor, 3, 1, 0), blr()});
    c.function("store_any", {i(Op::stvlx, 3, 0, 4), i(Op::stvrx, 3, 0, 5), blr()});
    // What stands between the parts matters: a store to the same place, the address itself, a jump that leaves one of them out, another use of the register.
    c.function("store_between", {li(6, 16), i(Op::lvlx, 0, 0, 4), i(Op::lvrx, 1, 4, 6), i(Op::stvx, 2, 0, 5), i(Op::vor, 3, 0, 1), blr()});
    c.function("address_moves", {i(Op::lvlx, 0, 0, 4), i(Op::addi, 4, 4, 16), i(Op::lvrx, 1, 0, 4), i(Op::vor, 3, 0, 1), blr()});
    c.function("left_out", {li(6, 16), i(Op::cmpi, 0, 0, 7, 0), beq(2), i(Op::lvlx, 0, 0, 4), i(Op::lvrx, 1, 4, 6), i(Op::vor, 3, 0, 1), blr()});
    c.function("joined_twice", {li(6, 16), i(Op::lvlx, 0, 0, 4), i(Op::lvrx, 1, 4, 6), i(Op::vor, 3, 0, 1), i(Op::vor, 7, 1, 0), i(Op::vxor, 8, 0, 1), blr()});
    c.function("three_stores", {li(6, 16), i(Op::stvlx, 3, 0, 4), i(Op::stvrx, 3, 4, 6), i(Op::stvlx, 3, 0, 5), blr()});
    c.function("load_between_stores", {li(6, 16), i(Op::stvlx, 3, 0, 4), i(Op::lvx, 7, 0, 5), i(Op::stvrx, 3, 4, 6), blr()});
    // 16 bytes at a time, r7 times: the loop every library has.
    c.function("copy_loop", {li(6, 16), mtctr(7), i(Op::lvlx, 0, 0, 4), i(Op::lvrx, 1, 4, 6), i(Op::vor, 0, 0, 1), i(Op::addi, 4, 4, 16), i(Op::stvlx, 0, 0, 5), i(Op::stvrx, 0, 5, 6),
                             i(Op::addi, 5, 5, 16), bdnz(-7), blr()});
    // As on processors without lvlx: two whole blocks, and vperm with the count of lvsl. The second address is 15 further, so that an aligned load stays in its block.
    c.function("permuted", {li(6, 15), i(Op::lvx, 0, 0, 4), i(Op::lvsl, 2, 0, 4), i(Op::lvx, 1, 4, 6), i(Op::vperm, 3, 0, 1, 2), blr()});
    std::string error;
    if (save(c.program(kVectorMemoryCode), std::filesystem::path(argv[1]) / "program", &error)) return 0;
    std::fprintf(stderr, "%s\n", error.c_str());
    return 1;
}
