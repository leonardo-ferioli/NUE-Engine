// A program of which only a part was translated, and a port that asks for the rest to be interpreted (interp::fall_back). Every test of the guests runs again and again, each time with other functions missing from the table: calls,
// returns, jumps, tail calls, handlers and tasks go from one kind of code to the other and back in every way that the guests have.
#pragma once

#include "nue_legacy/sh/interp/fall_back.hpp"
#include "pipeline_machine.hpp"
#include "pipeline_memory.hpp"

namespace nue::legacy::sh::test {

// Which functions are translated: turn 0 none, turn 1 all, then by chance.
inline unsigned& turn() { static unsigned n = 0; return n; }
inline constexpr unsigned kTurns = 14;
inline bool has_translation(unsigned function) { return turn() == 1 || (turn() > 1 && ((function + 1) * 0x9E3779B1u * (2 * turn() + 1)) >> 31); }
inline unsigned& deepest() { static unsigned n = 0; return n; }          // functions that were interpreted inside of each other's host frames

// The host of the pipeline tests, which stops at code that it does not have, with a `missing` that interprets.
class MixedHost final : public Host {
public:
    explicit MixedHost(PipelineHost& other) : other_(other) {}
    unsigned missed = 0;

    void run(Context& ctx, uint8_t* base, uint32_t until) override { other_.run(ctx, base, until); }
    void missing(Context& ctx, uint8_t* base) override {
        if (other_.table.enter(ctx, base)) return;
        ++missed;
        ++depth_;
        deepest() = std::max(deepest(), depth_);
        interp::fall_back(interpreter_, other_.table, ctx, base);
        --depth_;
    }
    void checkpoint(Context& ctx, uint8_t* base) override { other_.checkpoint(ctx, base); }
    void sleep(Context& ctx, uint8_t* base) override { other_.sleep(ctx, base); }
    void trapa(Context& ctx, uint8_t* base, uint32_t pc, unsigned number) override { other_.trapa(ctx, base, pc, number); }
    void prefetch(Context& ctx, uint8_t* base, uint32_t address) override { other_.prefetch(ctx, base, address); }
    void cache(Context& ctx, uint32_t address, CacheOp op) override { other_.cache(ctx, address, op); }
    uint64_t read(Context& ctx, uint32_t address, unsigned bytes) override { return other_.read(ctx, address, bytes); }
    void write(Context& ctx, uint32_t address, uint64_t value, unsigned bytes) override { other_.write(ctx, address, value, bytes); }

private:
    PipelineHost& other_;
    const interp::Interpreter interpreter_{SH_PROFILE, interp::make_access<SH_MEMORY>()};
    unsigned depth_ = 0;
};

struct MixedMachine : PipelineMachine {
    MixedHost mixed{host};
    MixedMachine(const char* file, const CodeModule& module, size_t bytes, uint32_t stack) : PipelineMachine(file, module, bytes, stack) {
        unsigned function = 0;
        for (const ProgramFunction& f : program.functions) if (!has_translation(function++)) host.table.set(f.address, nullptr);
        ctx.host = &mixed;
    }
};

}  // namespace nue::legacy::sh::test

static bool everything_is_interpreted() { return false; }

#define PipelineMachine MixedMachine                             // what `Guest` is made from
#include "interp_scenarios.hpp"
#undef PipelineMachine

TEST_CASE(host_frames) {
    deepest() = 0;
    many_interrupts();
    std::printf("  %u deep\n", deepest());
    CHECK(deepest() <= 2);                                         // the loop, and one handler
}
// The program calls functions that were taken away and functions that were not, and both are counted.
TEST_CASE(both_kinds_run) {
    Guest g;
    g.call("call", 5, g.at("twice"));
    CHECK_EQ(g.ctx.r[4], 10u);
    if (turn() == 0) CHECK(g.mixed.missed > 0);
    if (turn() == 1) CHECK_EQ(g.mixed.missed, 0u);
}

TEST_MAIN_BEGIN
for (turn() = 0; turn() < kTurns; ++turn()) {
    std::printf("---- turn %u\n", turn());
    RUN_FIRST_TESTS
    RUN_SCENARIOS
    RUN(host_frames);
    RUN(both_kinds_run);
}
TEST_MAIN_END
