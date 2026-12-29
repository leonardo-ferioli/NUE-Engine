// The translator's model of the pipelines (pipeline.hpp), which has no values and counts from the last pair, beside the interpreter's (vu/timing.hpp), which has them and counts from the start: streams of pairs made at
// random go through both, and at every pair both must be in the same cycle and see the same MAC, status, clip flags, Q, P and integer registers. The interpreter's model has its own tests against a console.
#include "random_programs.hpp"

#include "nue_legacy/ps2/vu/timing.hpp"
#include "nue_test.h"
#include "runtime/halves.hpp"

using namespace vu_test;
using namespace nue::legacy::ps2;
using namespace nue::legacy::ps2::vu_recomp;

namespace {

// One stream. With `settled`, what nobody could see before the next pair is taken for there after each one but the last: whatever follows, that must change nothing
struct Stream {
    Dice d;
    VuRegisters theirs, ours;
    vu::Timing time;
    Pipeline state;
    Flight f;
    bool pending = false;                                        // a packet that has not begun
    uint32_t next_number = 1;

    explicit Stream(uint32_t seed) : d(seed), theirs(registers(d)), ours(theirs), time(theirs), f(ours) {}
    static VuRegisters registers(Dice& d) {
        VuRegisters r;
        fill_registers(d, r);
        return r;
    }

    void arrive(const Arrivals& arrivals) {
        for (const Arrival& a : arrivals) {
            if (a.kind == Arrival::quotient) arrive_q(ours, f);
            else if (a.kind == Arrival::elementary) arrive_p(ours, f);
            else arrive_sticky(f, a.bits);
        }
    }
    void packet() {
        const uint32_t length = d.chance(60) ? d.below(12) : d.below(60);
        time.kicked(length);
        f.kick_end = f.kick_begin + uint64_t(vu::kQuadwordCycles) * length;
        pending = false;
    }

    void pair(bool settled) {
        const LowerWord lower = d.chance(8) ? XGKICK(1) : random_lower(d, 1);
        const vu::Instruction i = vu::decode(lower.word, random_upper(d).word);
        // To this pair
        time.issue(i);
        Arrivals arrivals;
        if (state.kicked && f.kick_end > f.t + state.cycles_to(i)) {
            state.wait(unsigned(std::min<uint64_t>(f.kick_end - f.t - 1, 255)), arrivals);
            f.t = f.kick_end - 1;
            arrive(arrivals);
            arrivals = {};
        }
        f.t += state.begin(i, arrivals);
        arrive(arrivals);
        CHECK_EQ(time.cycles(), f.t);
        if (pending && i.lower == vu::Lower::xgkick) packet();
        const bool kicking = pending;

        // What it sees
        const vu::Flags& seen_there = time.seen();
        CHECK_EQ(seen_there.mac, f.mac[seen(state.mac)]);
        CHECK_EQ(seen_there.clip, f.clip[seen(state.clip)]);
        CHECK_EQ(time.status(), f.low[seen(state.mac)] | together(f.tally[seen(state.sticky)]) | f.division);
        CHECK_EQ(time.q(), ours.q.u32);
        if (!i.p_cycles) CHECK_EQ(time.p(), ours.p.u32);          // the old one goes a cycle early when another begins, and nobody can look
        if (!i.vi_written) for (unsigned n = 1; n < 16; ++n) CHECK_EQ(time.branch_sees(n), state.old_of(n) < 0 ? uint32_t(ours.vi[n]) : f.old[state.old_of(n)]);

        // What it does
        if (leaves_flags(i.upper)) {
            const uint32_t mac = d.next() & 0xFFFF;
            vu::Flags& flags = time.change();
            flags.mac = mac;
            flags.status = vu::numbers::status_after_sum(flags.status, mac, 0);
            push(f.mac, mac);
            push(f.low, vu::numbers::summary(mac));
            if (i.lower != vu::Lower::fsset) {
                push(f.tally, f.tally[0]);
                f.tally[0].u32[d.below(4)] |= apart(vu::numbers::sticky(mac, 0)).u32[0];
            }
        }
        if (sets_clip(i)) {
            const uint32_t clip = d.next() & 0xFFFFFF;
            time.change().clip = clip;
            push(f.clip, clip);
        }
        if (i.lower == vu::Lower::fsset) {
            time.fsset(uint32_t(i.immediate));
            push(f.tally, apart(uint32_t(i.immediate)));
        }
        if (i.vi_written) {
            if (i.vi_late) push(f.old, uint32_t(ours.vi[i.vi_written]));
            theirs.vi[i.vi_written] = ours.vi[i.vi_written] = uint16_t(next_number++);
        }
        if (i.q_cycles) {
            const vu::numbers::Result v = {d.next(), d.chance(30) ? 0x20u : d.chance(30) ? 0x10u : 0u};
            time.divide(v, i.q_cycles);
            divide(f, v);
        }
        if (i.p_cycles) {
            const uint32_t v = d.next();
            time.elementary(v, i.p_cycles);
            f.p_next = v;
        }
        if (i.lower == vu::Lower::xgkick) {
            time.kick();
            f.kick_begin = std::max(f.t, f.kick_end);
            pending = true;
        } else if (kicking) {
            packet();
        }
        state.execute(i);
        if (settled) {
            Arrivals early;
            state.settle(kAnything, early);
            arrive(early);
        }
    }
    void end() {
        if (pending) packet();
        const uint64_t cycles = time.finish();
        Arrivals arrivals;
        const unsigned rest = state.finish(arrivals);
        arrive(arrivals);
        land(ours, f);
        CHECK_EQ(cycles, f.t - 1 + rest);
        CHECK(theirs.mac == ours.mac && theirs.status == ours.status && theirs.clip == ours.clip && theirs.q.u32 == ours.q.u32 && theirs.p.u32 == ours.p.u32);
    }
};

}  // namespace

TEST_CASE(streams_of_pairs) {
    for (uint32_t seed = 1; seed <= 4000 && nue_test::failures() < 20; ++seed) {
        Stream s(seed);
        const uint32_t pairs = 1 + s.d.below(120);
        for (uint32_t n = 0; n < pairs; ++n) s.pair((seed & 1) && n + 1 < pairs);
        s.end();
        if (nue_test::failures()) std::printf("  stream %u\n", seed);
    }
}

TEST_CASE(states_that_are_the_same) {
    Pipeline a, b;
    CHECK(a == b);
    const vu::Instruction sum = vu::decode(LNOP.word, ADD(xyzw, 3, 1, 2).word), nothing = vu::decode(LNOP.word, NOP.word);
    Arrivals none;
    a.begin(sum, none);
    a.execute(sum);
    CHECK(!(a == b));
    CHECK_EQ(seen(a.mac), 1u);
    // Nobody reads vf3 or a flag any more, and the program goes on for long: then nothing is left of the sum
    Pipeline settled = a;
    settled.settle(Ahead{}, none);
    CHECK(settled == b);
    // Four pairs later nothing is left of it either way
    for (int n = 0; n < 4; ++n) {
        a.begin(nothing, none);
        a.execute(nothing);
    }
    CHECK(a == b);
    CHECK_EQ(none.count, 0u);
}

TEST_MAIN_BEGIN
RUN(streams_of_pairs);
RUN(states_that_are_the_same);
TEST_MAIN_END
