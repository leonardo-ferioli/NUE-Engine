// What a run of a trace promises (runtime/trace.cpp), checked without a compiler: programs made by chance that are rewritten while they run (trace_random.hpp) are interpreted twice, and in the second run there is for
// every instruction in memory a run of the first one's trace that has an instruction there and whose bytes are all in memory. The comparison is written here once more, by itself.
#include "nue_test.h"
#include "trace_random.hpp"

#include <set>

using namespace nue::legacy::sm83;
using namespace nue::legacy::sm83::test;

struct Judge {
    std::vector<TraceRun> runs;
    std::vector<std::set<uint16_t>> begins;                        // where the instructions of each begin
    std::set<uint16_t> generated;
    unsigned checked = 0, in_generated = 0, broken = 0;
    Observer observer;

    explicit Judge(const Trace& trace) : runs(trace.runs()) {
        for (uint16_t a : trace.generated()) generated.insert(a);
        for (const TraceRun& r : runs) {
            std::set<uint16_t> places;
            for (size_t n = 0; n < r.bytes.size();) {
                uint8_t b[3] = {};
                for (size_t k = 0; k < 3 && n + k < r.bytes.size(); ++k) b[k] = r.bytes[n + k];
                places.insert(uint16_t(r.address + n));
                n += isa::decode(uint16_t(r.address + n), b).length;
            }
            begins.push_back(places);
        }
        observer.user = this;
        observer.interpreting = [](void* user, const Context& c) { static_cast<Judge*>(user)->judge(c); };
    }
    void judge(const Context& c) {
        const uint8_t bytes[3] = {peek(c, c.pc), peek(c, uint16_t(c.pc + 1)), 0};
        if (c.pc < 0x8000 || c.halt_bug || !(isa::decode(c.pc, bytes).flags & isa::kExists) || uint32_t(c.pc) + isa::decode(c.pc, bytes).length > 0x10000) return;
        if (generated.count(c.pc)) { ++in_generated; return; }
        ++checked;
        for (size_t n = 0; n < runs.size(); ++n) {
            if (!begins[n].count(c.pc)) continue;
            bool there = true;
            for (size_t k = 0; k < runs[n].bytes.size() && there; ++k) there = runs[n].changed[k] || peek(c, uint16_t(runs[n].address + k)) == runs[n].bytes[k];
            if (there) return;
        }
        if (broken++ == 0) std::printf("  no run has %04X at %llu\n", c.pc, static_cast<unsigned long long>(c.now));
    }
};

static void hold(const TraceOptions& options, unsigned programs_in_one, unsigned programs, unsigned* checked, unsigned* in_generated) {
    const RewrittenPrograms cartridge;
    for (unsigned first = 0; first < programs; first += programs_in_one) {
        Trace trace(options);
        for (unsigned n = first; n < first + programs_in_one; ++n) {
            Console m(cartridge.rom());
            cartridge.start(m, n);
            trace.watch(m.c);
            run(m.c, RewrittenPrograms::kUntil);
        }
        // Written and read again it promises the same.
        Trace copy;
        std::string error;
        CHECK(copy.read(trace.write(), &error));
        CHECK_STR(error.c_str(), "");
        CHECK(copy.write() == trace.write());
        Judge judge(copy);
        for (unsigned n = first; n < first + programs_in_one; ++n) {
            Console m(cartridge.rom());
            cartridge.start(m, n);
            m.c.observer = &judge.observer;
            run(m.c, RewrittenPrograms::kUntil);
        }
        CHECK_EQ(judge.broken, 0u);
        if (judge.broken) std::printf("  programs from %u\n", first);
        *checked += judge.checked;
        *in_generated += judge.in_generated;
    }
}

TEST_CASE(one_program) {
    unsigned checked = 0, in_generated = 0;
    hold({}, 1, 200, &checked, &in_generated);
    CHECK(checked > 20000);
}
// Several programs at the same address: more versions than a trace keeps.
TEST_CASE(many_programs) {
    unsigned checked = 0, in_generated = 0;
    hold({}, 20, 100, &checked, &in_generated);
    CHECK(checked > 100);
    CHECK(in_generated > 1000);
    hold({1000, 64}, 20, 40, &checked, &in_generated);
    hold({2, 0}, 2, 40, &checked, &in_generated);                  // nothing is remembered behind a run: they stay short
}

TEST_MAIN_BEGIN
RUN(one_program);
RUN(many_programs);
TEST_MAIN_END
