// Programs made at random from every instruction of the vector units, that always end: pairs whose registers are few, so that they get in each other's way; branches forward, one in the slot of another, after counts that
// they may not see yet; loops in loops; calls; packets one after the other; ends in the middle. A seed gives the same program to make_random.cpp and to the test, for one compiler builds both; another compiler may make
// another program of it.
//
// What an encoding means is asked of vu::decode: words are drawn until one is an instruction that suits the place.
#pragma once

#include "../vu/assembler.hpp"

#include "nue_legacy/ps2/vu/decode.hpp"
#include "nue_legacy/ps2/vu/vu.hpp"

#include <cstdint>
#include <vector>

namespace vu_test {

namespace vu = nue::legacy::ps2::vu;

class Dice {
public:
    explicit Dice(uint32_t seed) : state_(seed * 0x9E3779B9u ^ 0x6C078965u) {
        if (state_ == 0) state_ = 1;
        for (int n = 0; n < 8; ++n) next();
    }
    uint32_t next() {
        state_ ^= state_ << 13;
        state_ ^= state_ >> 17;
        state_ ^= state_ << 5;
        return state_ * 0x2545F491u;
    }
    uint32_t below(uint32_t n) { return uint32_t(uint64_t(next()) * n >> 32); }
    bool chance(uint32_t percent) { return below(100) < percent; }

private:
    uint32_t state_;
};

// A number to calculate with: often an ordinary one, sometimes one at the ends of what there is
inline uint32_t random_number(Dice& d) {
    const uint32_t sign = d.next() & 0x80000000;
    switch (d.below(10)) {
    case 0: return sign;
    case 1: return d.next();
    case 2: return sign | 0x7F000000 | (d.next() & 0xFFFFFF);
    case 3: return sign | (d.next() & 0x1FFFFFF);
    case 4: return sign | 0x3F800000;
    case 5: return d.below(0x800);
    default: return sign | (120 + d.below(16)) << 23 | (d.chance(50) ? d.next() & 0x7FFFFF : d.below(16) << 19);
    }
}

inline constexpr uint32_t kFew = ~0x0018C000u;                   // keeps the two registers in bits 11 to 20 among the first eight
inline constexpr unsigned kCounters = 13;                        // vi13 and vi14 count loops, vi15 has the link of a call: nothing else writes them

inline UpperWord random_upper(Dice& d) {
    if (d.chance(15)) return NOP;
    for (;;) {
        uint32_t w = d.next() & 0x01FFFFFF;
        if (d.chance(40)) w = (w & ~0x7FFu) | 0x3C | d.below(4) | d.below(12) << 6;                         // the second table has as many operations as the first
        if (d.chance(85)) w &= (w & 63) < 0x3C ? kFew & ~0x600u : kFew;
        if (vu::decode(vu::kLowerNop, w).upper != vu::Upper::unknown) return {w};
    }
}

inline LowerWord random_lower(Dice& d, unsigned unit) {
    static constexpr uint8_t kMain[] = {0x00, 0x00, 0x01, 0x01, 0x04, 0x05, 0x08, 0x08, 0x09, 0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x16, 0x17, 0x18, 0x1A, 0x1A, 0x1B, 0x1C};
    if (d.chance(10)) return LNOP;
    for (;;) {
        uint32_t w = d.next() & 0x01FFFFFF;
        if (d.chance(45)) w |= uint32_t(kMain[d.below(sizeof kMain)]) << 25;
        else if (d.chance(25)) w = 0x80000000 | (w & ~63u) | (0x30 + d.below(6));
        else w = 0x80000000 | (w & ~0x7FFu) | 0x3C | d.below(4) | (12 + d.below(20)) << 6;
        if (d.chance(85)) w &= kFew;
        const vu::Instruction i = vu::decode(w, vu::kUpperNop);
        if (i.lower == vu::Lower::unknown || vu::is_branch(i.lower) || i.lower == vu::Lower::xgkick || i.vi_written >= kCounters) continue;
        if (unit == 0 && vu::only_unit1(i.lower)) continue;
        return {w};
    }
}

class RandomProgram {
public:
    RandomProgram(uint32_t seed, unsigned unit) : unit_(unit), d_(seed) {
        at_ = d_.below(32) * 8;
        do sequence(3, 2, true); while (program_.pairs() < 40);
        finish();
        while (!calls_.empty()) {
            const int start = calls_.back();
            calls_.pop_back();
            program_.mark(start);
            sequence(1, 0, false);
            p(random_upper(d_), JR(15));
            pair();
        }
    }
    Program& program() { return program_; }
    uint32_t at() const { return at_; }                          // where it is loaded and started

private:
    void p(UpperWord u, LowerWord l) { program_(d_.chance(3) ? u | M_BIT | (d_.next() & (D_BIT | T_BIT)) : u, l); }              // which mean nothing here
    void pair() {
        if (d_.chance(6)) program_.loi(random_number(d_), random_upper(d_));
        else if (unit_ && d_.chance(4)) p(random_upper(d_), XGKICK(d_.below(8)));
        else p(random_upper(d_), random_lower(d_, unit_));
    }
    void pairs(uint32_t n) { while (n--) pair(); }
    // The same integer register again and again: a branch after them sees one of the older values
    uint32_t counts() {
        const uint32_t reg = 1 + d_.below(7);
        for (uint32_t n = d_.below(6); n > 0; --n) p(d_.chance(70) ? NOP : random_upper(d_), IADDI(reg, reg, int(d_.below(5)) - 2));
        return reg;
    }
    LowerWord conditional(uint32_t reg, int label) {
        const uint32_t other = d_.below(8);
        switch (d_.below(6)) {
        case 0: return IBEQ(reg, other, label);
        case 1: return IBNE(other, reg, label);
        case 2: return IBLTZ(reg, label);
        case 3: return IBGTZ(reg, label);
        case 4: return IBLEZ(reg, label);
        default: return IBGEZ(reg, label);
        }
    }
    UpperWord beside_a_branch() { return d_.chance(60) ? NOP : random_upper(d_); }

    void finish() {
        if (d_.chance(10)) {                                     // the end in the slot of a branch: the next program goes on where the branch went
            const int beyond = program_.label();
            p(NOP | E_BIT, d_.chance(50) ? B(beyond) : conditional(d_.below(8), beyond));
            pair();
            pairs(1 + d_.below(3));
            program_.mark(beyond);
            pair();
            return;
        }
        program_(random_upper(d_) | E_BIT, random_lower(d_, unit_));
        pair();
    }

    void forward(unsigned depth, unsigned loops, bool may_call) {
        const int over = program_.label();
        const uint32_t reg = counts();
        p(beside_a_branch(), conditional(reg, over));
        pair();
        sequence(depth - 1, loops, may_call);
        if (d_.chance(20)) finish();
        if (d_.chance(50)) {
            const int out = program_.label();
            p(beside_a_branch(), B(out));
            pair();
            program_.mark(over);
            sequence(depth - 1, loops, may_call);
            program_.mark(out);
        } else {
            program_.mark(over);
        }
        pair();
    }

    void branch_in_a_slot() {
        const int first = program_.label(), second = program_.label();
        p(beside_a_branch(), d_.chance(50) ? B(first) : conditional(d_.below(8), first));
        p(beside_a_branch(), d_.chance(50) ? B(second) : conditional(d_.below(8), second));
        pairs(1 + d_.below(3));
        program_.mark(first);
        pairs(2 + d_.below(3));
        program_.mark(second);
        pair();
    }

    void loop(unsigned depth, unsigned loops, bool may_call) {
        const uint32_t counter = kCounters - 1 + loops;
        p(random_upper(d_), IADDIU(counter, 0, 1 + d_.below(4)));
        const int again = program_.here();
        sequence(depth - 1, loops - 1, may_call);
        p(random_upper(d_), ISUBIU(counter, counter, 1));
        pairs(d_.below(3));
        p(beside_a_branch(), d_.chance(50) ? IBNE(counter, 0, again) : IBGTZ(counter, again));
        pair();
    }

    void call() {
        if (known_.size() < 2) {
            known_.push_back(program_.label());
            calls_.push_back(known_.back());
        }
        p(random_upper(d_), BAL(15, known_[d_.below(uint32_t(known_.size()))]));
        pair();
    }

    void sequence(unsigned depth, unsigned loops, bool may_call) {
        for (uint32_t n = 1 + d_.below(3); n > 0; --n) {
            const uint32_t what = d_.below(12);
            const bool room = program_.pairs() < 100;
            if (what < 2 && depth && room) forward(depth, loops, may_call);
            else if (what == 2 && depth && loops && room) loop(depth, loops, may_call);
            else if (what == 3 && may_call && room) call();
            else if (what == 4 && room) branch_in_a_slot();
            else if (what == 5 && unit_) for (uint32_t k = 1 + d_.below(3); k > 0; --k) { p(random_upper(d_), XGKICK(d_.below(8))); pairs(d_.below(4)); }
            else pairs(1 + d_.below(8));
        }
    }

    unsigned unit_;
    Dice d_;
    Program program_;
    uint32_t at_ = 0;
    std::vector<int> known_, calls_;                             // the calls there are, and those that are not written yet
};

inline constexpr uint32_t kRandomPrograms = 160;
inline unsigned random_unit(uint32_t seed) { return seed % 5 == 0 ? 0u : 1u; }

// ---------------------------------------------------------------------------------------------------- what a program finds
inline void fill_registers(Dice& d, nue::legacy::ps2::VuRegisters& r) {
    r.vf[0].f32[3] = 1.0f;
    for (unsigned n = 1; n < 32; ++n) for (uint32_t& lane : r.vf[n].u32) lane = random_number(d);
    for (unsigned n = 1; n < 16; ++n) r.vi[n] = uint16_t(d.chance(40) ? d.below(8) : d.chance(60) ? d.below(0x400) : d.next());
    for (uint32_t& lane : r.acc.u32) lane = random_number(d);
    r.acc_over = uint8_t(d.chance(70) ? 0 : d.below(16));
    r.q.u32 = random_number(d);
    r.p.u32 = random_number(d);
    r.i.u32 = random_number(d);
    r.r = 0x3F800000 | (d.next() & 0x7FFFFF);
    r.status = d.next() & 0xFFF;
    r.mac = d.next() & 0xFFFF;
    r.clip = d.next() & 0xFFFFFF;
}
// Numbers, small whole numbers, and tags of short packets
inline void fill_data(Dice& d, std::vector<uint8_t>& data) {
    for (size_t at = 0; at + 16 <= data.size(); at += 16) {
        uint32_t v[4];
        const uint32_t kind = d.below(3);
        for (uint32_t& lane : v) lane = kind == 0 ? d.below(0x400) : random_number(d);
        if (kind == 2) {
            v[0] = d.below(5) | (d.chance(85) ? 0x8000u : 0u);
            v[1] = d.below(4) << 26 | (1 + d.below(4)) << 28;
        }
        std::memcpy(data.data() + at, v, 16);
    }
}

}  // namespace vu_test
