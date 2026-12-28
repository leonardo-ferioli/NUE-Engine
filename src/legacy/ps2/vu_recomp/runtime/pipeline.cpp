// The pipelines without their values (pipeline.hpp): the same rules as vu/timing.hpp, counted from the pair that began last instead of from the start of the program, so that two places of a program can be compared.
#include "nue_legacy/ps2/vu_recomp/pipeline.hpp"

#include "nue_legacy/ps2/vu/timing.hpp"

#include <algorithm>

namespace nue::legacy::ps2::vu_recomp {

namespace {

constexpr unsigned kNever = ~0u;

bool same(const RegisterSet& a, const RegisterSet& b) { return a.vf[0] == b.vf[0] && a.vf[1] == b.vf[1] && a.vi == b.vi; }
void keep(RegisterSet& of, const RegisterSet& these) {
    of.vf[0] &= these.vf[0];
    of.vf[1] &= these.vf[1];
    of.vi &= these.vi;
}

// The division and the FSSETs change the same bits of status, so their order counts. The next of them; of two at once, the FSSET.
struct Next { unsigned cycles; int set; };                       // set: its age, or -1 for the division
Next next_of(const Pipeline& p) {
    Next next = {p.q ? p.q : kNever, -1};
    for (int age = 3; age >= 0; --age) {
        if (p.sets[age] == kNoSet) continue;
        const unsigned cycles = vu::kFlagCycles - unsigned(age);
        if (cycles <= next.cycles) next = {cycles, age};
        break;                                                   // the older one is the earlier one
    }
    return next;
}
void arrive(Pipeline& p, const Next& next, Arrivals& arrivals) {
    if (next.set < 0) {
        arrivals.add(Arrival::quotient);
        p.q = 0;
    } else {
        arrivals.add(Arrival::sticky, p.sets[next.set]);
        p.sets[next.set] = kNoSet;
    }
}

// Of the versions of a flag, those that somebody `pairs` pairs on may not see yet
constexpr uint8_t unseen_by(unsigned pairs) { return pairs >= vu::kFlagCycles ? uint8_t(0) : uint8_t((1u << (vu::kFlagCycles - pairs)) - 1); }

}  // namespace

unsigned Pipeline::cycles_to(const Instruction& i) const {
    unsigned cycles = i.reads.meets(written[0]) ? 4 : i.reads.meets(written[1]) ? 3 : i.reads.meets(written[2]) ? 2 : 1;
    if (i.waits_q) cycles = std::max<unsigned>(cycles, q);
    if (i.waits_p && p) cycles = std::max<unsigned>(cycles, p - 1u);
    return cycles;
}

void Pipeline::pass(unsigned cycles, Arrivals& arrivals) {
    for (Next next = next_of(*this); next.cycles <= cycles; next = next_of(*this)) arrive(*this, next, arrivals);
    if (p && p <= cycles) {
        arrivals.add(Arrival::elementary);
        p = 0;
    }
    if (q) q = uint8_t(q - cycles);
    if (p) p = uint8_t(p - cycles);
    last = uint8_t(last > cycles ? last - cycles : 0);
    for (unsigned age = 4; age-- > 0;) sets[age] = age >= cycles ? sets[age - cycles] : kNoSet;
    for (unsigned age = 3; age-- > 0;) written[age] = age >= cycles ? written[age - cycles] : RegisterSet{};
    const auto older = [cycles](uint8_t mask) { return cycles < 4 ? uint8_t(mask << cycles & 15) : uint8_t(0); };
    mac = older(mac);
    sticky = older(sticky);
    clip = older(clip);
}

unsigned Pipeline::begin(const Instruction& i, Arrivals& arrivals) {
    const unsigned cycles = cycles_to(i);
    pass(cycles, arrivals);
    if (cycles > 1) chain = chain_length = 0;
    if (i.p_cycles && p) {                                       // another elementary function begins one cycle before this one arrives, and nobody can look in between
        arrivals.add(Arrival::elementary);
        p = 0;
    }
    kicked = false;
    return cycles;
}

void Pipeline::execute(const Instruction& i) {
    written[0] = i.writes;
    if (i.fmac) last = vu::kRegisterCycles;
    if (leaves_flags(i.upper)) mac |= 1;
    if (leaves_flags(i.upper) || i.lower == Lower::fsset) sticky |= 1;
    if (sets_clip(i)) clip |= 1;
    if (i.lower == Lower::fsset) sets[0] = uint16_t(uint32_t(i.immediate) & 0xC00);
    if (i.q_cycles) q = i.q_cycles;
    if (i.p_cycles) p = i.p_cycles;
    if (i.vi_written && i.vi_late) {
        chain_length = uint8_t(chain == i.vi_written ? std::min<unsigned>(chain_length + 1u, kOldValues) : 1u);
        chain = i.vi_written;
    } else {
        chain = chain_length = 0;
    }
    kicked = i.lower == Lower::xgkick;
}

void Pipeline::wait(unsigned cycles, Arrivals& arrivals) {
    if (cycles == 0) return;
    pass(cycles, arrivals);
    chain = chain_length = 0;
}

void Pipeline::settle(const Ahead& ahead, Arrivals& arrivals) {
    keep(written[0], ahead.reads[2]);                            // it is there for the fourth pair after it
    keep(written[1], ahead.reads[1]);
    keep(written[2], ahead.reads[0]);
    mac &= unseen_by(std::min(ahead.mac, ahead.status));
    sticky &= unseen_by(ahead.status);
    clip &= unseen_by(ahead.clip);
    for (Next next = next_of(*this); next.cycles != kNever && next.cycles <= (next.set < 0 ? ahead.q : ahead.status); next = next_of(*this)) arrive(*this, next, arrivals);
    if (p && p <= ahead.p) {
        arrivals.add(Arrival::elementary);
        p = 0;
    }
    if (last <= ahead.end + 1u) last = 0;
    if (chain && !(ahead.chains >> chain & 1)) chain = chain_length = 0;
}

unsigned Pipeline::finish(Arrivals& arrivals) {
    const unsigned cycles = std::max({1u, unsigned(last), unsigned(q), unsigned(p)});
    pass(std::max(cycles, vu::kFlagCycles), arrivals);
    return cycles;
}

bool operator==(const Pipeline& a, const Pipeline& b) {
    for (unsigned n = 0; n < 3; ++n) if (!same(a.written[n], b.written[n])) return false;
    for (unsigned n = 0; n < 4; ++n) if (a.sets[n] != b.sets[n]) return false;
    return a.mac == b.mac && a.sticky == b.sticky && a.clip == b.clip && a.q == b.q && a.p == b.p && a.last == b.last && a.chain == b.chain && a.chain_length == b.chain_length && a.kicked == b.kicked;
}

Instruction understood(unsigned unit, uint32_t lower_word, uint32_t upper_word) {
    const Instruction i = vu::decode(lower_word, upper_word);
    if (unit != 0 || !vu::only_unit1(i.lower)) return i;
    Instruction upper = vu::decode(vu::kLowerNop, upper_word);
    upper.lower_word = lower_word;
    return upper;
}

}  // namespace nue::legacy::ps2::vu_recomp
