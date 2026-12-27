// Quantised loads and stores as recompiled code, through GQRs that are read at run time.
#include "quantized/harness.hpp"

using namespace nue::legacy::ppc;
using namespace nue::legacy::ppc::test;

int main(int argc, char** argv) {
    if (!machine().open(argc, argv)) return 1;
    RUN(every_load);
    RUN(every_store);
    RUN(known_results);
    RUN(every_address);
    RUN(a_register_the_guest_writes);
    RUN(what_the_bridge_sees);
    RUN(the_pipe);
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
