// A program of functions made at random, the same every time. They call each other by name, through pointers, through the host and the system, in loops and in branches; some keep to the
// calling convention and some take and give registers of their own choice. Each only reads registers that hold something it may count on: its own numbers, what a call
// gives, and whatever a function called by name, and all it calls, leaves alone. That is what the passes have to get right.
#pragma once
#include "passes/operands.hpp"
#include "passes/two_programs.hpp"

#include <algorithm>
#include <bit>

namespace nue::legacy::ppc::test {

inline constexpr uint32_t kWildHost = 0xC0000008, kPointers = 0x400, kLevels = 4, kPerLevel = 26;

class Wild {
public:
    Wild(Cpu cpu, uint64_t seed) : wide_(cpu == Cpu::Cell), profile_(tool::profile(cpu)), c_(cpu, kCode), state_(seed) { add_helpers(c_, cpu); }
    Program program();

private:
    // What may be read at a place of a function. Bits of registers.
    struct Ready {
        uint32_t r = 0, f = 0;          // general; floating-point, first halves
        uint32_t h = 0;                 // second halves
        uint8_t cr = 0;                 // fields, bit n for CRn
        bool carry = false;
        uint32_t slots = 0;             // doublewords of the frame
        uint32_t own = 0;               // of r: written by this function itself since the last call
        uint8_t cr_own = 0;             // of cr: written by this function. mfcr is not asked for what a call left in the others (README.md)
        Ready operator&(const Ready& o) const { return {r & o.r, f & o.f, h & o.h, uint8_t(cr & o.cr), carry && o.carry, slots & o.slots, own & o.own, uint8_t(cr_own & o.cr_own)}; }
    };
    struct Made {                       // a finished function
        std::string name;
        bool by_convention = true;
        uint32_t in = 0, out = 1u << 3; // general registers
        uint32_t fin = 0, fout = 0;
        uint8_t cr_out = 0;
        bool carry_out = false;
        tool::passes::Regs loses;       // everything that another function sees changed
        bool unknown = false;           // calls something without a name: every scratch register is lost
    };
    static constexpr int kFrame = 256, kOwn = 0x28, kSlots = 0x60, kFloatSaves = 0xA0;                    // slots: 8 of 8 bytes
    static constexpr uint32_t kScratch = 0x1FF9;    // r0, r3-r12

    uint32_t random() { state_ ^= state_ << 13; state_ ^= state_ >> 7; state_ ^= state_ << 17; return uint32_t(state_ >> 11); }
    int below(int n) { return int(random() % uint32_t(n)); }
    bool chance(int percent) { return below(100) < percent; }
    int pick(uint32_t bits) {                       // one of them; there has to be one
        for (int skip = below(std::popcount(bits)); skip > 0; --skip) bits &= bits - 1;
        return std::countr_zero(bits);
    }

    void put(const Word& w) { code_.push_back(w); }
    template <class... A> void op(Op o, A... a) { put(i(o, a...)); }
    int to() { return pick((kept_ | kScratch) & ~held_); }                 // where a result goes
    void wrote(int r) { ready_.r |= 1u << r; ready_.own |= 1u << r; }
    void flag(int field) { ready_.cr |= uint8_t(1u << field); ready_.cr_own |= uint8_t(1u << field); }
    int from() { return pick(ready_.r); }
    int base() { const uint32_t b = ready_.r & ~1u; return b ? pick(b) : -1; }                            // r0 is no address and no operand of addi

    void statement(int depth);
    void integer();
    void carries();
    void flags();
    void floats();
    void memory();
    void branch(int depth);
    void loop(int depth);
    void set_up(const Made& g, bool by_name);
    void after(const Made& g, bool by_name);
    void call();
    void call_pointer();
    void system_call();
    void reservation();
    void leave_traces();

    Made function(uint32_t level, uint32_t index, bool by_convention);
    std::vector<Word> prologue(int style) const;
    std::vector<Word> epilogue(int style) const;

    const bool wide_;
    const tool::Profile& profile_;
    Code c_;
    uint64_t state_;
    std::vector<Made> made_;                        // the deepest level first
    size_t usable_ = 0;                             // of them, those below the level at work
    std::vector<uint32_t> pointers_;                // indices of the functions a pointer may name, in the order of the table

    // the function at work
    std::vector<Word> code_;
    Ready ready_;
    uint32_t kept_ = 0, fkept_ = 0, held_ = 0;      // registers of the caller it uses; registers that no statement may change now
    uint8_t cr_kept_ = 0;
    bool unknown_ = false, counting_ = false;       // it calls something without a name; it is inside a loop
    tool::passes::Regs loses_;                      // what the functions it calls change
    int at_ = 0;                                    // where its text will begin, less the prologue
};

inline void Wild::integer() {
    static constexpr Op kThree[] = {Op::add, Op::subf, Op::mullw, Op::mulhw, Op::mulhwu, Op::divwu, Op::divw};
    static constexpr Op kLogic[] = {Op::and_, Op::or_, Op::xor_, Op::nand, Op::nor, Op::eqv, Op::andc, Op::orc, Op::slw, Op::srw};
    static constexpr Op kOne[] = {Op::extsb, Op::extsh, Op::cntlzw};
    const int a = from(), b = from(), d = to();
    const uint32_t record = chance(15) ? uint32_t(tool::kRc) : 0u;
    switch (below(wide_ ? 10 : 8)) {
        case 0: put(i(kThree[below(7)], {d, a, b}, record | (chance(5) ? uint32_t(tool::kOe) : 0u))); break;                         // SO stays, and every comparison takes it along
        case 1: put(i(kLogic[below(10)], {d, a, b}, record)); break;
        case 2: put(i(kOne[below(3)], {d, a}, record)); break;
        case 3: put(i(Op::rlwinm, {d, a, below(32), below(32), below(32)}, record)); break;
        case 4: if (const int x = base(); x > 0) { op(Op::addi, d, x, below(4000) - 2000); wrote(d); } return;
        case 5: op(Op::xori, d, a, below(65536)); wrote(d); return;
        case 6: op(Op::mulli, d, a, below(200) - 100); wrote(d); return;
        case 7:                                     // what it changes has to be there already
            if (const uint32_t w = ready_.r & (kept_ | kScratch) & ~held_; w) { const int t = pick(w); op(Op::rlwimi, t, a, below(32), below(32), below(32)); wrote(t); }
            return;
        case 8: op(Op::rldicl, d, a, below(64), below(64)); wrote(d); return;
        default: put(i(Op::mulld, {d, a, b}, record)); break;
    }
    wrote(d);
    if (record) flag(0);
}
inline void Wild::carries() {
    const int a = from(), b = from(), d = to();
    switch (below(6)) {
        case 0: op(Op::addc, d, a, b); break;
        case 1: op(Op::srawi, d, a, below(32)); break;
        case 2: op(Op::subfic, d, a, below(100)); break;
        case 3: op(Op::addic, d, a, below(100) - 50); break;
        default:
            if (!ready_.carry) { op(Op::subfc, d, a, b); break; }
            put(i(chance(50) ? Op::adde : Op::subfe, {d, a, b}));
    }
    wrote(d);
    ready_.carry = true;
}
inline void Wild::flags() {
    const uint8_t fields = uint8_t(0xE3 | cr_kept_);
    const int field = pick(fields);
    if (ready_.cr && chance(25)) {                  // bits; of the field that gets one, the other three have to be there
        const int target = pick(ready_.cr) * 4 + below(4), a = pick(ready_.cr) * 4 + below(4), b = pick(ready_.cr) * 4 + below(4);
        static constexpr Op kBits[] = {Op::crand, Op::cror, Op::crxor, Op::crnor, Op::crandc};
        if ((fields >> (target / 4) & 1) != 0) op(kBits[below(5)], target, a, b);
        return;
    }
    if (ready_.cr_own && chance(20)) {              // one bit as a number, out of all of them
        const int bit = pick(ready_.cr_own) * 4 + below(4), d = to();
        op(Op::mfcr, d);
        op(Op::rlwinm, d, d, (bit + 1) & 31, 31, 31);
        return wrote(d);
    }
    const int a = from();
    switch (below(3)) {
        case 0: op(Op::cmpi, field, 0, a, below(200) - 100); break;
        case 1: op(Op::cmpl, field, 0, a, from()); break;
        default: op(Op::cmp, field, 0, a, from()); break;
    }
    flag(field);
}
inline void Wild::floats() {
    const uint32_t targets = 0x3FFF | fkept_;
    const int d = pick(targets);
    const auto single = [&] { ready_.f |= 1u << d; ready_.h |= 1u << d; };
    if (!ready_.f || chance(25)) { op(Op::lfs, d, below(64) * 4 + 0x800, 13); return single(); }
    const int a = pick(ready_.f), b = pick(ready_.f), c = pick(ready_.f);
    switch (below(wide_ ? 6 : 8)) {
        case 0: op(Op::fadds, d, a, b); return single();
        case 1: op(Op::fsubs, d, a, b); return single();
        case 2:                                     // by a number below 1, so that nothing becomes infinite: which of two NaNs comes out of a sum is the host's affair
        case 3:
            if (a == d || b == d) return;
            op(Op::lfs, d, 0xA00 + below(16) * 4, 13);
            if (c & 1) op(Op::fmuls, d, a, d); else op(Op::fmadds, d, a, d, b);
            return single();
        case 4: op(Op::fmr, d, a); ready_.f |= 1u << d; return;             // the second half stays what it was
        case 5: op(Op::fadd, d, a, b); ready_.f |= 1u << d; return;
        default: {
            const uint32_t pairs = ready_.f & ready_.h;
            if (!pairs) return;
            const int x = pick(pairs), y = pick(pairs);
            op(chance(50) ? Op::ps_add : Op::ps_merge10, d, x, y);
            return single();
        }
    }
}
inline void Wild::memory() {
    const int word = below(256) * 4, slot = below(8), slot_at = kSlots + slot * 8;
    switch (below(8)) {
        case 0: { const int d = to(); op(Op::lwz, d, word, 13); return wrote(d); }
        case 1: { const int d = to(); op(Op::lha, d, word, 13); return wrote(d); }
        case 2: op(Op::stw, from(), word, 13); return;
        case 3: op(Op::sth, from(), word + 2, 13); return;
        case 4: op(wide_ ? Op::std : Op::stw, from(), slot_at, 1); ready_.slots |= 1u << slot; return;
        case 5:                                     // a number that comes back from the frame
            if (ready_.slots) { const int d = to(); op(wide_ ? Op::ld : Op::lwz, d, kSlots + pick(ready_.slots) * 8, 1); wrote(d); }
            return;
        case 6: if (ready_.f) op(Op::stfs, pick(ready_.f), 0x900 + below(32) * 4, 13); return;
        default:                                    // a floating-point number as an integer, through the frame
            if (const uint32_t free = (0x3FFF | fkept_) & ~ready_.f; ready_.f && free) {
                const int t = pick(free), d = to();
                op(Op::fctiwz, t, pick(ready_.f));
                op(Op::stfd, t, slot_at, 1);
                op(Op::lwz, d, slot_at + 4, 1);
                ready_.slots &= ~(1u << slot);
                wrote(d);
            }
            return;
    }
}
inline void Wild::reservation() {
    const uint32_t free = kScratch & ~held_ & ~1u;
    const int address = pick(free), d = pick(free & ~(1u << address)), s = from();
    if (s == address || s == d) return;
    op(Op::addi, address, 13, below(256) * 4);
    op(Op::lwarx, d, 0, address);
    op(Op::stwcx_rc, s, 0, address);
    wrote(address);
    wrote(d);
    flag(0);
}

// if (bit) { ... }: afterwards only what both ways leave there may be read.
inline void Wild::branch(int depth) {
    if (!ready_.cr) return flags();
    const int bit = pick(ready_.cr) * 4 + below(4), sense = chance(50) ? 12 : 4;
    const Ready before = ready_;
    std::vector<Word> outside = std::move(code_);
    code_.clear();
    for (int n = 1 + below(4); n > 0; --n) statement(depth + 1);
    std::vector<Word> inside = std::move(code_);
    code_ = std::move(outside);
    put(bc_to(sense, bit, int(inside.size()) + 1));
    code_.insert(code_.end(), inside.begin(), inside.end());
    ready_ = ready_ & before;
}
// The second time round only what the first one left there may be read: without calls that is everything, with a call at the end the registers that no call loses.
inline void Wild::loop(int depth) {
    const bool calls = !counting_ && kept_ != 0 && usable_ != 0 && chance(50), counting = counting_;
    const int times = 1 + below(3);
    const uint32_t held = held_;
    int counter = -1;                               // CTR
    if (calls || counting) {
        const uint32_t free = (calls ? kept_ : kept_ | kScratch) & ~held_ & ~1u;
        if (!free) return;
        counter = pick(free);
        put(li(counter, times));
        ready_.r &= ~(1u << counter);
        held_ |= 1u << counter;
    } else {
        const int t = to();
        put(li(t, times));
        put(mtctr(t));
        wrote(t);
    }
    if (calls) ready_ = {ready_.r & kept_, ready_.f & fkept_, ready_.h & fkept_, uint8_t(ready_.cr & cr_kept_), false, ready_.slots, 0, uint8_t(ready_.cr_own & cr_kept_)};
    if (const uint32_t free = (calls ? kept_ : kScratch) & ~held_; !ready_.r && free) {
        const int t = pick(free);
        put(li(t, below(1000)));
        wrote(t);
    }
    if (ready_.r) {
        counting_ = true;                           // no other calls, and nobody else counts in CTR
        const Ready head = ready_;
        const size_t begin = code_.size();
        for (int n = 2 + below(4); n > 0; --n) statement(depth + 1);
        if (calls) call();
        ready_ = ready_ & head;
        const int back = -int(code_.size() - begin);
        if (counter < 0) put(bdnz(back));
        else { put(i(Op::addic_rc, counter, counter, -1)); put(bne(back - 1)); }
        counting_ = counting;
    }
    held_ = held;
}

inline void Wild::set_up(const Made& g, bool by_name) {
    const uint32_t held = held_;
    for (uint32_t rest = g.in; rest; rest &= rest - 1) {
        const int r = std::countr_zero(rest);
        // What an earlier call left there is an argument for nobody but a function called by name: a number of its own may stay where it is.
        if (!(by_name && (ready_.r & ready_.own & (1u << r)) && chance(50))) {
            const int a = from();
            if (a != r) put(mr(r, a)); else put(i(Op::addi, r, r, 1));
            wrote(r);
        }
        held_ |= 1u << r;
    }
    held_ = held;
    for (uint32_t rest = g.fin; rest; rest &= rest - 1) {
        const int f = std::countr_zero(rest);
        op(Op::lfs, f, below(64) * 4 + 0x800, 13);
        ready_.f |= 1u << f;
        ready_.h |= 1u << f;
    }
}
inline void Wild::after(const Made& g, bool by_name) {
    using namespace tool::passes;
    uint32_t r = kScratch, f = 0x3FFF, h = 0x3FFF;
    uint8_t cr = 0xE3;
    if (by_name) {                                  // exactly what it changes
        if (!g.unknown) { r = 0; f = 0; h = 0; cr = 0; }
        r |= uint32_t(g.loses.lo);
        f |= uint32_t(g.loses.lo >> 32);
        h |= uint32_t(wide_ ? g.loses.lo >> 32 : g.loses.hi);
        cr |= uint8_t(g.loses.hi >> (kCr - 64));
    }
    ready_.r = (ready_.r & ~r) | g.out;
    ready_.f = (ready_.f & ~f) | g.fout;
    ready_.h = (ready_.h & ~h) | g.fout;
    ready_.cr = uint8_t((ready_.cr & ~cr) | (by_name ? g.cr_out : 0));
    ready_.cr_own &= uint8_t(~cr);
    ready_.carry = by_name && g.carry_out;
    ready_.own = 0;
    unknown_ = unknown_ || !by_name || g.unknown;
    if (by_name) loses_ |= g.loses;
}
inline void Wild::call() {
    if (!usable_ || !ready_.r) return;
    const Made& g = made_[size_t(below(int(usable_)))];
    if (((g.out | g.in) & ~kScratch & ~kept_) != 0 || (g.in & held_) != 0 || (g.out & held_) != 0 || (uint32_t(g.loses.lo) & held_) != 0) return;             // it wants or gives a register that this one has not saved
    set_up(g, true);
    put(bl(g.name));
    after(g, true);
}
inline void Wild::call_pointer() {
    std::vector<uint32_t> there;
    for (uint32_t k = 0; k < pointers_.size(); ++k) if (pointers_[k] < usable_) there.push_back(k);
    if (there.empty() || !ready_.r) return;
    const uint32_t slot = there[size_t(below(int(there.size())))];
    const Made& g = made_[pointers_[slot]];
    set_up(g, false);
    op(Op::lwz, 12, int(kPointers + 4 * slot), 13);
    put(mtctr(12));
    put(bctrl());
    after(g, false);
}
inline void Wild::system_call() {                   // the hook reads r3 and r4, and changes r3, r4, r12, f2 and CR0
    if (held_ & (1u << 3 | 1u << 4 | 1u << 11 | 1u << 12)) return;
    Made hook;
    hook.in = 1u << 3 | 1u << 4;
    set_up(hook, false);
    put(li(11, below(100)));
    wrote(11);
    put(i(Op::sc, {}));
    ready_.r |= 1u << 3 | 1u << 4 | 1u << 12;
    ready_.own &= ~(1u << 3 | 1u << 4 | 1u << 12);
    ready_.f |= 1u << 2;
    ready_.h |= 1u << 2;
    ready_.cr |= 1;
    ready_.cr_own &= 0xFE;
    unknown_ = true;
}

inline void Wild::statement(int depth) {
    if (!ready_.r) { const int d = to(); put(li(d, below(2000) - 1000)); return wrote(d); }
    const int what = below(100);
    if (what < 30) return integer();
    if (what < 38) return carries();
    if (what < 48) return flags();
    if (what < 60) return floats();
    if (what < 72) return memory();
    if (what < 74) return reservation();
    if (what < 84 && depth < 3) return branch(depth);
    if (what < 89 && depth < 2) return loop(depth);
    if (counting_ || depth > 1) return integer();                                                         // no calls inside loops but the one they end with
    if (what < 94) return call();
    if (what < 97) return call_pointer();
    system_call();
}

// Ways to save: one store each, stmw or std in a row, the compilers' helpers.
inline std::vector<Word> Wild::prologue(int style) const {
    std::vector<Word> w = {mflr(0), i(wide_ ? Op::std : Op::stw, 0, wide_ ? 16 : 4, 1), i(wide_ ? Op::stdu : Op::stwu, 1, -kFrame, 1)};
    const int first = kept_ ? std::countr_zero(kept_) : 32, size = wide_ ? 8 : 4;
    if (style == 2 && first < 32) { w.push_back(i(Op::addi, 11, 1, kFrame)); w.push_back(bl_to(uint32_t(at_) + uint32_t(w.size()) * 4, c_.address("savegpr_14") + uint32_t(first - 14) * 4)); }
    else if (style == 1 && first < 32 && !wide_) w.push_back(i(Op::stmw, first, kFrame - (32 - first) * 4, 1));
    else for (int r = first; r < 32; ++r) if (kept_ >> r & 1) w.push_back(i(wide_ ? Op::std : Op::stw, r, kFrame - (32 - r) * size, 1));
    if (cr_kept_) { w.push_back(i(Op::mfcr, 12)); w.push_back(i(Op::stw, 12, 0x20, 1)); }
    for (int f = 30; f < 32; ++f) if (fkept_ >> f & 1) {
        w.push_back(i(Op::stfd, f, kFloatSaves + (f - 30) * 16, 1));
        if (!wide_) w.push_back(i(Op::psq_st, f, kFloatSaves + (f - 30) * 16 + 8, 1, 0, 0));
    }
    return w;
}
inline std::vector<Word> Wild::epilogue(int style) const {
    std::vector<Word> w;
    const int first = kept_ ? std::countr_zero(kept_) : 32, size = wide_ ? 8 : 4;
    for (int f = 30; f < 32; ++f) if (fkept_ >> f & 1) {
        if (!wide_) w.push_back(i(Op::psq_l, f, kFloatSaves + (f - 30) * 16 + 8, 1, 0, 0));
        w.push_back(i(Op::lfd, f, kFloatSaves + (f - 30) * 16, 1));
    }
    if (cr_kept_) { w.push_back(i(Op::lwz, 12, 0x20, 1)); w.push_back(i(Op::mtcrf, 0x38, 12)); }
    if (style == 2 && first < 32) {
        const uint32_t at = uint32_t(at_) + uint32_t(prologue(style).size() + code_.size() + w.size() + 1) * 4;
        w.push_back(i(Op::addi, 11, 1, kFrame));
        w.push_back(raw(0x48000000 | ((c_.address("restgpr_14") + uint32_t(first - 14) * 4 - at) & 0x03FFFFFC)));
        return w;
    }
    if (style == 1 && first < 32 && !wide_) w.push_back(i(Op::lmw, first, kFrame - (32 - first) * 4, 1));
    else for (int r = first; r < 32; ++r) if (kept_ >> r & 1) w.push_back(i(wide_ ? Op::ld : Op::lwz, r, kFrame - (32 - r) * size, 1));
    for (const Word& e : {i(wide_ ? Op::ld : Op::lwz, 0, kFrame + (wide_ ? 16 : 4), 1), mtlr(0), i(Op::addi, 1, 1, kFrame), blr()}) w.push_back(e);
    return w;
}

// At its end a function adds every number it may still count on to one in memory, so that a register which is not what it should be shows, also when the results do not
// depend on it.
inline void Wild::leave_traces() {
    const auto add = [&](int r, int place) { op(Op::lwz, 0, place, 13); op(Op::add, 0, 0, r); op(Op::stw, 0, place, 13); };
    const uint32_t both = 1u << 0 | 1u << 12, aside = ready_.r & both;                                  // these two are needed
    for (const int r : {0, 12}) if (aside >> r & 1) op(Op::stw, r, kOwn + r, 1);
    for (uint32_t rest = ready_.r & ~both; rest; rest &= rest - 1) { const int r = std::countr_zero(rest); add(r, 0x980 + 4 * r); }
    for (const int r : {0, 12}) if (aside >> r & 1) { op(Op::lwz, 12, kOwn + r, 1); add(12, 0x980 + 4 * r); }
    for (uint32_t rest = ready_.f; rest; rest &= rest - 1) {
        const int f = std::countr_zero(rest);
        op(Op::stfs, f, kOwn + 16, 1);
        op(Op::lwz, 12, kOwn + 16, 1);
        add(12, 0x900 + 4 * f);
    }
    for (uint32_t rest = ready_.cr; rest; rest &= rest - 1) {
        const int field = std::countr_zero(rest);
        for (const int bit : {below(2), 2 + below(2)}) {                // by a branch: mfcr is only asked for fields of its own
            put(li(12, 0));
            put(bc_to(4, field * 4 + bit, 2));
            put(li(12, 1 + bit));
            add(12, 0xA40 + 4 * field);
        }
    }
    ready_.r &= ~both;
    ready_.own &= ~both;
}

inline Wild::Made Wild::function(uint32_t level, uint32_t index, bool by_convention) {
    using namespace tool::passes;
    Made m;
    m.name = "f" + std::to_string(level) + "_" + std::to_string(index);
    m.by_convention = by_convention;
    m.in = (1u << (3 + 1 + below(4))) - 8;                                 // r3 to r3, r4, r5 or r6
    m.fin = chance(40) ? 2u : 0u;
    m.fout = chance(40) ? 2u : 0u;
    if (!by_convention) {
        // r11, r12 and r0 belong to the prologue and the epilogue. r29 is taken from the caller, r28 given to it.
        if (chance(50)) m.in |= 1u << (7 + below(4));
        if (chance(30)) m.in |= 1u << 29;
        if (chance(60)) m.out |= 1u << (5 + below(6));
        if (chance(30)) m.out |= 1u << 28;
        if (chance(40)) m.cr_out = uint8_t(1u << (5 + below(3)));
        m.carry_out = chance(30);
        if (chance(30)) m.fout |= 1u << (9 + below(4));
    }
    kept_ = below(4) == 0 ? 0 : 0xFFFFFFFFu << (32 - 1 - below(6));
    if (m.out >> 28 & 1) kept_ &= 0xE0000000u;                              // what it gives it does not save
    fkept_ = chance(30) ? uint32_t(2 + below(2)) << 30 : 0;
    cr_kept_ = chance(30) ? uint8_t(4 << below(3)) : uint8_t(0);
    int style = below(3);
    if (!by_convention && style == 2) style = 0;                            // the helpers use r11
    code_.clear();
    ready_ = {};
    ready_.r = m.in;
    ready_.f = ready_.h = m.fin;
    held_ = 0;
    unknown_ = counting_ = false;
    loses_ = {};
    if (chance(70)) for (uint32_t rest = kept_ & ~m.in; rest && ready_.r; rest &= rest - 1) if (chance(60)) { const int r = std::countr_zero(rest); put(mr(r, from())); wrote(r); }
    for (int n = 6 + below(14); n > 0; --n) statement(0);
    if (level < kLevels - 1) for (int n = 1 + below(2); n > 0; --n) { if (chance(70)) call(); else call_pointer(); statement(0); }

    leave_traces();
    // The results: one number out of several.
    if (!ready_.r) { put(li(3, 1)); wrote(3); }
    if (ready_.cr_own) { const int bit = pick(ready_.cr_own) * 4 + below(4); op(Op::mfcr, 0); op(Op::rlwinm, 0, 0, (bit + 1) & 31, 31, 31); wrote(0); }
    if (ready_.carry) { op(Op::addze, 0, from()); wrote(0); }
    const int a = from(), b = from(), c = from();
    op(Op::add, 0, a, b);
    op(Op::xor_, 12, 0, c == 0 ? b == 0 ? 0 : b : c);
    ready_.r &= ~(1u << 0 | 1u << 12);
    for (uint32_t rest = m.out & ~8u; rest; rest &= rest - 1) put(i(Op::addi, std::countr_zero(rest), 12, below(100)));
    for (uint32_t rest = m.fout; rest; rest &= rest - 1) op(Op::lfs, std::countr_zero(rest), 0x800 + below(64) * 4, 13);
    for (uint32_t n = 0; n < 8; ++n) if (m.cr_out >> n & 1) op(Op::cmpi, int(n), 0, 12, below(200) - 100);
    if (m.carry_out) op(Op::addic, 3, 12, -1); else op(Op::addi, 3, 12, 7);

    at_ = int(c_.here());
    std::vector<Word> whole = prologue(style);
    const std::vector<Word> end = epilogue(style);
    whole.insert(whole.end(), code_.begin(), code_.end());
    whole.insert(whole.end(), end.begin(), end.end());
    c_.function(m.name, whole);

    // What it changes: every instruction's results but those it puts back, and what the functions it calls change.
    m.unknown = unknown_;
    m.loses = loses_;
    for (const Word& w : whole) m.loses |= touch(tool::decode(w.word, 0, profile_), profile_).written;
    m.loses = m.loses - (range(kGpr + 14, kGpr + 31) | range(kFpr + 14, kFpr + 31) | range(kCr + 2, kCr + 4) | one(kGpr + 1));
    if (!wide_) m.loses = m.loses - range(kHalf + 14, kHalf + 31);
    if (style == 2) m.loses |= one(kGpr) | one(kGpr + 11);
    if (m.out >> 28 & 1) m.loses |= one(kGpr + 28);
    return m;
}

inline Program Wild::program() {
    for (uint32_t level = kLevels; level-- != 0;) {
        usable_ = made_.size();
        for (uint32_t k = 0; k < kPerLevel; ++k) {
            const bool by_convention = level == 0 || chance(50);
            made_.push_back(function(level, k, by_convention));
            if (by_convention && level != 0 && chance(50)) pointers_.push_back(uint32_t(made_.size() - 1));
        }
    }
    // A function for the interrupts, which leaves nothing in the scratch registers as it was.
    c_.function("handler", {li(0, -1), li(3, -1), li(4, -1), li(5, -1), li(6, -1), li(7, -1), li(8, -1), li(9, -1), li(10, -1), li(11, -1), li(12, -1), mtctr(0), i(Op::mtcrf, 0xC7, 0), i(Op::addic, 0, 0, 1), blr()});
    std::vector<uint32_t> data;
    for (uint32_t k = 0; k < kPointers / 4; ++k) { const uint32_t v = random() * 2654435761u; data.push_back(v >> below(16)); }
    for (const uint32_t p : pointers_) data.push_back(c_.address(made_[p].name));
    data.resize(0x800 / 4);
    for (uint32_t k = 0; k < 64; ++k) data.push_back(std::bit_cast<uint32_t>(float(below(2001) - 1000) / 64.0f));
    data.resize(0xA00 / 4);
    for (uint32_t k = 0; k < 16; ++k) data.push_back(std::bit_cast<uint32_t>(float(below(2001) - 1000) / 1024.0f));
    return c_.program(c_.address("f0_0"), kData, data, kDataBytes);
}

inline int write_wild_guest(int argc, char** argv, Cpu cpu) {
    if (argc != 2) return 2;
    return save_both(Wild(cpu, 0x1234567890ABCDEFull).program(), argv);
}

}  // namespace nue::legacy::ppc::test
