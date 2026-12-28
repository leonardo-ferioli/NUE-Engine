// The recompiler's test of control flow, interpreted: every function of its guest with an interrupt at each instruction, the host's stack dropped at two of three of them, at system calls
// and in a host function; and the cycles of whole functions, which that test has counted by hand. Its last part, about a jump table that was changed, is not for an interpreter: it
// goes where the table says.
#define main flow_main
#include "a32/flow/run.cpp"
#undef main

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    for (const A32Module* const module : {&flow4_module, &flow5_module}) {
        Machine m;
        g_counts = {};
        if (!m.open(argv[1], *module)) return 1;
        ways(m, module == &flow5_module);
        std::printf("%s: %d polls, %d times without the host's stack\n", module->name, g_counts.polls, g_counts.drops);
        CHECK(g_counts.polls > 100 && g_counts.drops > 100);
        cycles(m);
    }
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
