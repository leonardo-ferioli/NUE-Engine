// The same functions of the SH-4 in flat memory, without a clock, and with their literals read from memory.
#include "plain_sh4.h"

#define PIPELINE_FILE NUE_GUEST_DIR_plain_sh4 "/plain_sh4.nshp"
#define PIPELINE_MODULE plain_module
#define PIPELINE_RAM 0
#include "pipeline_first.hpp"

TEST_CASE(no_time) {
    Guest g;
    g.call("by_hand", 100);
    CHECK_EQ(g.ctx.cycles, uint64_t(0));
    CHECK_EQ(g.host.checkpoints, 0u);
    // A literal that the program changes while it runs: the address that calls() loads from its pool.
    g.word(g.at("sum") + 0x24, g.at("leaf"));
    CHECK_EQ(g.call("calls", 7), 7u);
}

TEST_MAIN_BEGIN
RUN_FIRST_TESTS
RUN(no_time);
TEST_MAIN_END
