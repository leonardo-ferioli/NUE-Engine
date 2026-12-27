// Programs put together by chance (interp_chance.hpp), translated and interpreted: whole functions with everything that the emitter and the analysis decide about them, blocks, labels, slots, loops, calls, tail calls, modes of the
// FPU, and the count of the time. Every other run stops the processor again and again on both sides, at other places: translated code comes back at a label, with nothing but its context.
#include "fpu_memory.hpp"
#include "interp_chance.hpp"
#include "pipeline_memory.hpp"
#include "single_machine.hpp"

#include <memory>

extern const nue::legacy::sh::CodeModule chance_sh2_module, chance_sh4_module;

using namespace nue::legacy::sh;
using namespace nue::legacy::sh::test;

namespace {

constexpr uint64_t kMostSteps = 3000000;                         // a program that is still running then does not end

struct Watch { uint64_t steps = 0; };
bool too_long(void* watch, uint32_t) { return ++static_cast<Watch*>(watch)->steps > kMostSteps; }

// `every`: the functions that are entered from outside. The tool takes for granted that one which the program calls by itself is entered in the mode of the FPU that those calls have (analyse/modes.md), and the first of each group
// is one that nobody calls.
template <class M, Profile P> void programs(const char* file, const CodeModule& module, size_t ram, uint32_t window, uint32_t stack, uint32_t seed, unsigned every, unsigned runs) {
    const auto both = std::make_unique<Both<M, P>>(file, module, ram);
    Chance chance(seed);
    both->fill(window, 0x1000, chance);
    CHECK_EQ(both->program.functions.size(), size_t(kChanceFunctions));
    unsigned wrong = 0, stops = 0;
    uint64_t longest = 0, instructions = 0;
    for (size_t k = 0; k < both->program.functions.size(); k += every) {
        const ProgramFunction& f = both->program.functions[k];
        for (unsigned run = 0; run < runs; ++run) {
            Context s = any_processor<P>(chance);
            s.r[8] = window + 0x800;
            s.gbr = s.r[8] + 0x80;
            s.r[15] = stack;
            s.pr = kHostReturn;
            const bool sliced = run & 1;

            Side<M>& a = both->translated;
            a.begin(s, f.address);
            a.host.slice = sliced ? 1 + chance.below(60) : 0;
            if (sliced) a.ctx.yield_at = a.ctx.cycles + a.host.slice;
            enter_guest(a.ctx);
            for (uint64_t turn = 0; turn < kMostSteps && a.ctx.pc != kHostReturn; ++turn) { unpark(a.ctx); a.host.table.once(a.ctx, a.base()); }
            leave_guest(a.ctx);

            Side<M>& b = both->interpreted;
            b.begin(s, f.address);
            b.host.slice = sliced ? 1 + chance.below(60) : 0;
            if (sliced) b.ctx.yield_at = b.ctx.cycles + b.host.slice;
            Watch watch;
            enter_guest(b.ctx);
            while (b.ctx.pc != kHostReturn && watch.steps <= kMostSteps) { unpark(b.ctx); both->interpreter.run(b.ctx, b.base(), kHostReturn, &too_long, &watch); }
            leave_guest(b.ctx);

            ++nue_test::checks();
            stops += unsigned(a.host.checkpoints.size());
            longest = std::max(longest, watch.steps);
            instructions += watch.steps;
            const std::string difference = both->difference(Time::cycles);
            if (difference.empty() && a.ctx.pc == kHostReturn) continue;
            ++nue_test::failures();
            if (++wrong <= 10) std::printf("  FAIL %s at %08X, run %u%s: %s\n", f.name.c_str(), unsigned(f.address), run, sliced ? ", stopped again and again" : "", difference.c_str());
        }
    }
    std::printf("  %llu instructions, %llu in the longest run; translated code was stopped %u times\n", static_cast<unsigned long long>(instructions), static_cast<unsigned long long>(longest), stops);
    CHECK(instructions > 50000);
    CHECK(stops > 300);
}

}  // namespace

TEST_CASE(sh2) {
    constexpr Profile p = Profile::sh2;
    programs<PipelineMemory<p>, p>(NUE_GUEST_DIR_interp_chance_sh2 "/interp_chance_sh2.nshp", chance_sh2_module, kRamBytes, ram_of(p) + kData, ram_of(p) + kStack, 0x1234567u, 1, 12);
}
TEST_CASE(sh4) {
    programs<FpuMemory, Profile::sh4>(NUE_GUEST_DIR_interp_chance_sh4 "/interp_chance_sh4.nshp", chance_sh4_module, kFpuRamBytes, kFpuRam + 0x30000, kFpuStack, 0x7654321u, kChanceInGroup, 60);
}

TEST_MAIN_BEGIN
RUN(sh2);
RUN(sh4);
TEST_MAIN_END
