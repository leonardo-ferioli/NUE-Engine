#include "guest.h"

#include "run.hpp"

using namespace integer_test;

int main(int argc, char** argv) {
    if (argc != 3) return 2;
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    static constexpr struct { const char* name; void (*run)(Run&); } kCases[] = {{"flags", run_flags}, {"conditions", run_conditions}, {"partial", run_partial}, {"muldiv", run_muldiv}, {"shifts", run_shifts}, {"bits", run_bits},
        {"strings", run_strings}, {"stack_games", run_stack_games}, {"switch", run_switch}, {"atomic", run_atomic}, {"system", run_system}};
    for (const auto& one : kCases) {
        if (std::strcmp(argv[2], one.name) != 0) continue;
        Run r;
        if (!r.guest.open(argv[1], guest_module, &r.machine)) return 1;
        try {
            one.run(r);
        } catch (const std::exception& e) {
            std::printf("  the guest stopped: %s\n", e.what());
            return 1;
        }
        std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
        return nue_test::failures() || !nue_test::checks() ? 1 : 0;
    }
    std::printf("no case %s\n", argv[2]);
    return 2;
}
