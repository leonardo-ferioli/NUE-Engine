#include "guest.h"

#include "run.hpp"

#include <cstring>
#include <exception>

int main(int argc, char** argv) {
    if (argc != 3) return 2;
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    simd_test::Run r;
    if (!r.guest.open(argv[1], guest_module, &r.chip)) return 1;
    x86_host_float(r.guest.ctx.mxcsr);
    try {
        if (std::strcmp(argv[2], "instructions") == 0) simd_test::run_instructions(r);
        else if (std::strcmp(argv[2], "programs") == 0) simd_test::run_programs(r);
        else return 2;
    } catch (const std::exception& e) {
        std::printf("  the guest stopped: %s\n", e.what());
        return 1;
    }
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() || !nue_test::checks() ? 1 : 0;
}
