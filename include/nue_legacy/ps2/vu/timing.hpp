// What a program sees of a vector unit's pipelines. The unit does not hide them: a program that reads a flag, Q or P too early gets the old one, and programs are written for that.
//
//   Timing time(registers);
//   for each pair:  time.issue(i);                               goes on to the cycle in which the pair begins, waiting where the unit waits
//                   ... the operations, which ask time.q(), time.seen(), time.change(), ...
//   cycles = time.finish();                                      everything has arrived; the registers hold the last state of the flags, Q and P
//
// A pair begins one cycle after the one before, unless it has to wait. With T for the cycle in which it begins:
//   vf registers, loaded vi   there at T + 4. Who reads one of the lanes before that waits until then, for each lane by itself. ACC, I and R are there for the next pair, and so are calculated integer registers
//   MAC, status, clip         seen from T + 4 on. Nobody waits for them
//   Q                         seen from T + 7 on (DIV, SQRT) or T + 13 (RSQRT), with the divider's bits of status. WAITQ and another division wait for it, nobody else
//   P                         seen after 11 to 54 cycles, the same; but WAITP and another elementary function wait one cycle less
//   branches                  a conditional branch sees the old value of an integer register that was calculated in the cycle directly before it. When the instructions before that one wrote it too, each a cycle after the
//                             other, it sees the value from before the first of them, up to four. After a wait it sees the new one. What an instruction found in the flags is seen at once
//   XGKICK                    a packet takes two cycles for a quadword. A second XGKICK before the end: the pair after it waits until the first packet is gone
// Registers are written here at once, because whoever could see the old value waits; the rest is kept with the cycle in which it is seen.
//
// Where it comes from: ps2tek, "VU Pipelining" (facts: the latencies), the answers of a console in ps2autotests (tests/vu), the tests of Play! (tools/VuTest), and the behaviour of PCSX2 where the others are silent (a
// branch directly after its register, FSSET and FCSET in the pipeline of the flags).
#pragma once

#include "nue_legacy/ps2/vu/operations.hpp"

#include <algorithm>

namespace nue::legacy::ps2::vu {

inline constexpr unsigned kRegisterCycles = 4, kFlagCycles = 4, kDivCycles = 7, kRsqrtCycles = 13, kQuadwordCycles = 2;
// 0 for whatever is not one of them
constexpr unsigned elementary_cycles(Lower op) {
    switch (op) {
    case Lower::esadd: return 11;
    case Lower::ercpr: case Lower::esqrt: case Lower::esum: return 12;
    case Lower::eleng: case Lower::ersadd: case Lower::ersqrt: return 18;
    case Lower::erleng: return 24;
    case Lower::esin: return 29;
    case Lower::eexp: return 44;
    case Lower::eatan: case Lower::eatanxy: case Lower::eatanxz: return 54;
    default: return 0;
    }
}

class Timing {
public:
    // Nothing is on its way: what the registers hold is seen.
    explicit Timing(VuRegisters& r) : r_(r), division_(r.status & kDivisionStatus) { flags_[0] = {0, {r.mac, r.status & kSumStatus, r.clip}}; }

    void issue(const Instruction& i) {
        unsigned wait = 0;
        if (i.reads.meets(written_[0])) [[unlikely]] wait = 3;
        else if (i.reads.meets(written_[1])) [[unlikely]] wait = 2;
        else if (i.reads.meets(written_[2])) [[unlikely]] wait = 1;
        uint64_t at = std::max(now_ + 1 + wait, hold_);
        if (i.waits_q && q_at_ != kNever) at = std::max(at, q_at_);
        if (i.waits_p && p_at_ != kNever) at = std::max(at, p_at_ - 1);
        const uint64_t passed = at - now_;
        now_ = at;
        written_[2] = passed == 1 ? written_[1] : passed == 2 ? written_[0] : RegisterSet{};
        written_[1] = passed == 1 ? written_[0] : RegisterSet{};
        written_[0] = i.writes;
        if (i.fmac) last_ = at + kRegisterCycles;
        if (i.vi_written) {
            writes_[vi_count_ & 3] = {at, i.vi_written, i.vi_late, r_.vi[i.vi_written]};
            ++vi_count_;
        }
    }
    uint64_t cycles() const { return now_ + 1 - kFirst; }         // since the program began, with the pair that was issued last

    // ---- flags
    const Flags& seen() const {
        unsigned n = newest_;
        while (flags_[n].at + kFlagCycles > now_) n = (n - 1) & 7;
        return flags_[n].flags;
    }
    uint32_t status() {                                           // with the divider's bits
        settle(now_);
        return seen().status | division_;
    }
    // The newest flags, for an instruction of this pair to change
    Flags& change() {
        if (flags_[newest_].at != now_) {
            const unsigned next = (newest_ + 1) & 7;
            flags_[next] = {now_, flags_[newest_].flags};
            newest_ = next;
        }
        return flags_[newest_].flags;
    }
    // FSSET: the bits of status that stay become those of n. What a sum of the same pair adds to them is lost.
    void fsset(uint32_t n) {
        Flags& f = change();
        f.status = (f.status & numbers::kStatusSums) | (n & kSumStatus & numbers::kStatusSticky);
        settle(now_);
        sets_[set_count_++] = {now_ + kFlagCycles, n & 0xC00};
    }

    // ---- Q and P
    uint32_t q() {
        if (q_at_ <= now_) settle(q_at_);
        return r_.q.u32;
    }
    void divide(const numbers::Result& result, unsigned cycles) { // the pair has waited for the one before
        q();
        q_next_ = result;
        q_at_ = now_ + cycles;
    }
    uint32_t p() {
        if (p_at_ <= now_) arrive_p();
        return r_.p.u32;
    }
    void elementary(uint32_t result, unsigned cycles) {
        if (p_at_ != kNever) arrive_p();                          // one cycle before its time: this pair cannot look at it any more
        p_next_ = result;
        p_at_ = now_ + cycles;
    }

    // ---- the integer register n as a conditional branch sees it
    uint32_t branch_sees(unsigned n) const {
        uint32_t value = r_.vi[n];
        for (unsigned back = 1; back <= 4; ++back) {
            const Write& w = writes_[(vi_count_ - back) & 3];
            if (w.n != n || !w.late || w.at + back != now_) break;
            value = w.old;
        }
        return value;
    }

    // ---- XGKICK: it was executed; its packet begins, and is so long
    void kick() {
        hold_ = std::max(hold_, kick_end_);
        kick_begin_ = std::max(now_, kick_end_);
    }
    void kicked(uint32_t quadwords) { kick_end_ = kick_begin_ + uint64_t(kQuadwordCycles) * quadwords; }

    // The program is over. Returns its cycles: until the last thing that it began has arrived, except a packet.
    uint64_t finish() {
        uint64_t end = std::max(now_ + 1, last_);
        if (q_at_ != kNever) end = std::max(end, q_at_);
        if (p_at_ != kNever) { end = std::max(end, p_at_); arrive_p(); }
        settle(kNever - 1);
        const Flags& f = flags_[newest_].flags;
        r_.mac = f.mac;
        r_.status = f.status | division_;
        r_.clip = f.clip;
        return end - kFirst;
    }

private:
    static constexpr uint64_t kNever = ~uint64_t(0), kFirst = 16;
    struct Stamped { uint64_t at = 0; Flags flags; };
    struct Write { uint64_t at = 0; unsigned n = 0; bool late = false; uint16_t old = 0; };
    struct Set { uint64_t at = 0; uint32_t bits = 0; };

    // The divider's results and the FSSETs that arrive until `until`, in their order
    void settle(uint64_t until) {
        for (;;) {
            const bool set = set_count_ != 0 && sets_[0].at <= until, division = q_at_ <= until;
            if (set && (!division || sets_[0].at <= q_at_)) {
                division_ = (division_ & numbers::kStatusDivision) | sets_[0].bits;
                --set_count_;
                for (unsigned n = 0; n < set_count_; ++n) sets_[n] = sets_[n + 1];
            } else if (division) {
                r_.q.u32 = q_next_.bits;
                division_ = numbers::status_after_division(division_, q_next_.events);
                q_at_ = kNever;
            } else {
                return;
            }
        }
    }
    void arrive_p() {
        r_.p.u32 = p_next_;
        p_at_ = kNever;
    }

    VuRegisters& r_;
    uint64_t now_ = kFirst - 1, last_ = 0, hold_ = 0;
    RegisterSet written_[3];                                      // by the pairs that began one, two and three cycles before the next one can
    Stamped flags_[8];                                            // the last eight states: at most four of them are not seen yet
    unsigned newest_ = 0;
    uint32_t division_;
    Set sets_[8];                                                 // at most one in each of the last four cycles, for there is one lower half in a pair
    unsigned set_count_ = 0;
    uint64_t q_at_ = kNever, p_at_ = kNever;
    numbers::Result q_next_;
    uint32_t p_next_ = 0;
    Write writes_[4];
    unsigned vi_count_ = 0;
    uint64_t kick_begin_ = 0, kick_end_ = 0;
};

}  // namespace nue::legacy::ps2::vu
