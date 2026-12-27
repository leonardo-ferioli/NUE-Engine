// Forty programs made by chance that are rewritten while they run (trace_random.hpp), translated from one trace: they end as the interpreter ends them, and what is interpreted is only what no translation can have. This is
// the promise of a trace, kept by the tool: one run is enough.
#include "nue_test.h"
#include "trace_random.hpp"

#include "sm83_ram_random.h"

using namespace nue::legacy::sm83;
using namespace nue::legacy::sm83::test;

TEST_CASE(one_trace_is_enough) {
    const RewrittenPrograms programs;
    const std::vector<uint8_t> rom = read_bytes(NUE_GUEST_DIR_sm83_ram_random "/sm83_ram_random.gb");
    CHECK(rom == programs.rom());
    CHECK(sm83_ram_random_program.ram_block_count > 100);
    if (rom.size() != 0x10000) return;
    uint64_t in_memory = 0;
    for (unsigned n = 0; n < RewrittenPrograms::kPrograms; ++n) {
        Console plain(rom);
        programs.start(plain, n);
        Trace trace;
        for (unsigned attempt = 0; attempt < 6; ++attempt) {
            Console m(rom);
            programs.start(m, n);
            m.c.program = &sm83_ram_random_program;
            Listener listener(m);
            Random random{n * 100 + attempt};
            if (attempt == 0) {
                run(plain.c, RewrittenPrograms::kUntil);
                run(m.c, RewrittenPrograms::kUntil);
            } else for (uint64_t at = 0; at < RewrittenPrograms::kUntil;) {
                at += 1 + random(attempt == 1 ? 8 : 200 * 8);
                run(m.c, std::min<uint64_t>(at, RewrittenPrograms::kUntil));
            }
            const bool same = same_state(m.c, plain.c, "program", attempt ? "cut" : "whole") && m.memory() == plain.memory() && m.accesses == plain.accesses;
            if (!same) { std::printf("  program %u, attempt %u\n", n, attempt); print_difference(m.accesses, plain.accesses); }
            CHECK(same);
            CHECK_EQ(listener.left, 0u);
            if (listener.left) std::printf("  program %u, attempt %u: the first one interpreted was at %04X\n", n, attempt, listener.first);
            if (!same || listener.left) break;
        }
        // How much of it was in memory: the test is about something.
        Console traced(rom);
        programs.start(traced, n);
        trace.watch(traced.c);
        run(traced.c, RewrittenPrograms::kUntil);
        in_memory += trace.counters().memory + trace.counters().generated;
    }
    CHECK(in_memory > 5000);
}

TEST_MAIN_BEGIN
RUN(one_trace_is_enough);
TEST_MAIN_END
