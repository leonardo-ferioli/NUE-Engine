// The scalar floating-point instructions as recompiled code, on either kind of processor, with and without exact_single.
#include "float/harness.hpp"

using namespace nue::legacy::ppc;
using namespace nue::legacy::ppc::test;

int main(int argc, char** argv) {
    if (!guest().open(argc, argv)) return 1;
    RUN(arithmetic_against_the_model);
    RUN(status_against_the_model);
    RUN(known_results);
    RUN(the_host_and_its_modes);
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
