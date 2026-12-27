// The paired-single instructions as recompiled code, for the processors of GameCube and Wii U, under each set of options (guest.cmake).
#include "paired/harness.hpp"

#if defined(NUE_PAIRED_FMA)
#include <cpuid.h>
#endif

using namespace nue::legacy::ppc;
using namespace nue::legacy::ppc::test;

int main(int argc, char** argv) {
#if defined(NUE_PAIRED_FMA)                                             // compiled with -mfma, as a port for PCs is
    unsigned a = 0, b = 0, c = 0, d = 0;
    if (!__get_cpuid(1, &a, &b, &c, &d) || (c & (1u << 12 | 1u << 27 | 1u << 28)) != (1u << 12 | 1u << 27 | 1u << 28)) return std::puts("this processor has no fused instructions"), 77;
#endif
    if (!guest().open(argc, argv)) return 1;
    RUN(arithmetic_against_the_model);
    RUN(every_instruction_is_told_apart);
    RUN(known_results);
    RUN(the_second_half);
    RUN(matrix_product);
    RUN(rounding_modes_in_a_row);
    RUN(locked_cache);
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
