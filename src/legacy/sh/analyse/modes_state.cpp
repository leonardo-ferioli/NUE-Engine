#include "analyse/modes_state.hpp"

#include <algorithm>
#include <cstddef>

namespace nue::legacy::sh::recomp::modes {

static constexpr size_t kMostSlots = 64;

Bit both(Bit a, Bit b) {
    if (a.of == Bit::kNumber) return a.set ? b : a;
    if (b.of == Bit::kNumber) return b.set ? a : b;
    if (!a.known() || a.of != b.of) return {};
    return a.set == b.set ? a : Bit{Bit::kNumber, false};
}
Bit either(Bit a, Bit b) { return opposite(both(opposite(a), opposite(b))); }
Bit differ(Bit a, Bit b) {
    if (!a.known() || !b.known()) return {};
    if (a.of == Bit::kNumber) return a.set ? opposite(b) : b;
    if (b.of == Bit::kNumber) return b.set ? opposite(a) : a;
    return a.of == b.of ? Bit{Bit::kNumber, a.set != b.set} : Bit{};
}

Word number(uint32_t v) { Word w; w.kind = Word::number; w.value = v; return w; }
Word given(uint8_t what) { Word w; w.kind = Word::given; w.of = what; return w; }
Word of_bits(Bit pr, Bit sz) {
    Word w;
    if (!pr.known() && !sz.known()) return w;
    w.kind = Word::bits;
    w.bit = {pr, sz};
    return w;
}

Bit Word::at(unsigned which) const {
    switch (kind) {
        case number: return {Bit::kNumber, (value >> (19 + which) & 1) != 0};
        case given: return value == 0 && pairs == 0 ? Bit{of, false} : Bit{};
        case bits: return bit[which];
        case unknown: break;
    }
    return {};
}

Word add(const Word& a, const Word& b) {
    if (b.kind == Word::number && b.value == 0) return a;        // also when all that is known of it are the two bits
    if (a.kind == Word::number && b.kind == Word::number) return number(a.value + b.value);
    if (a.kind == Word::number && b.kind == Word::given) return add(b, a);
    if (a.kind != Word::given || b.kind != Word::number) return {};
    Word w = a;
    w.value += b.value;
    return w;
}
Word subtract(const Word& a, const Word& b) { return b.kind == Word::number ? add(a, number(0u - b.value)) : Word{}; }

Word logic(const Word& a, const Word& b, Bit (*bit)(Bit, Bit), uint32_t (*whole)(uint32_t, uint32_t)) {
    if (a.kind == Word::number && b.kind == Word::number) return number(whole(a.value, b.value));
    return of_bits(bit(a.at(kPrBit), b.at(kPrBit)), bit(a.at(kSzBit), b.at(kSzBit)));
}
Word and_words(const Word& a, const Word& b) { return logic(a, b, both, [](uint32_t x, uint32_t y) { return x & y; }); }
Word or_words(const Word& a, const Word& b) { return logic(a, b, either, [](uint32_t x, uint32_t y) { return x | y; }); }
Word xor_words(const Word& a, const Word& b) { return logic(a, b, differ, [](uint32_t x, uint32_t y) { return x ^ y; }); }

Word further(const Word& a, Bit sz, int times) {
    const uint32_t step = uint32_t(times * 4);
    if (sz.of == Bit::kNumber) return add(a, number(sz.set ? 2 * step : step));
    if (sz.of != kFpscr || a.kind != Word::given) return {};
    const int pairs = a.pairs + (sz.set ? -times : times);       // the other way round: 8, and 4 less when it was set
    if (pairs < -100 || pairs > 100) return {};
    Word w = add(a, number(sz.set ? 2 * step : step));
    w.pairs = int8_t(pairs);
    return w;
}

// ---- memory
static bool on_stack(const Word& address) { return address.kind == Word::given && address.of == 15; }

// The distance from one place to another, with SZ at the entry clear or set.
static int32_t distance(const Word& from, const Slot& to, int sz) { return int32_t(to.value - from.value) + 4 * sz * (to.pairs - from.pairs); }

Word State::load(const Word& address) const {
    if (on_stack(address)) for (const Slot& s : stack) if (s.value == address.value && s.pairs == address.pairs) return s.word;
    return {};
}
void State::forget(const Word& address, unsigned bytes) {
    if (!on_stack(address)) return;
    std::erase_if(stack, [&](const Slot& s) {
        for (int sz : {0, 1}) if (const int32_t d = distance(address, s, sz); d > -4 && d < int32_t(bytes)) return true;
        return false;
    });
}
void State::store(const Word& address, const Word& value) {
    if (!on_stack(address)) return;
    forget(address, 4);
    // What the function pushed first is what it needs last: that stays when there are too many.
    if (value.kind != Word::unknown && stack.size() < kMostSlots) stack.push_back({address.value, address.pairs, value});
}
void State::forget_below(const Word& stack_pointer) {
    if (!on_stack(stack_pointer)) { stack.clear(); return; }
    std::erase_if(stack, [&](const Slot& s) { return distance(stack_pointer, s, 0) < 0 || distance(stack_pointer, s, 1) < 0; });
}

State entered() {
    State s;
    for (uint8_t k = 0; k < kGiven; ++k) s.r[k] = given(k);
    return s;
}
State stranger() { return {}; }

// ---- where two ways meet
bool meet(Word* into, const Word& other, std::vector<uint32_t>* lost) {
    if (*into == other) return false;
    if (lost) for (const Word* w : {static_cast<const Word*>(into), &other}) if (w->kind == Word::number) lost->push_back(w->value);
    const auto common = [&](unsigned which) { const Bit a = into->at(which), b = other.at(which); return a == b ? a : Bit{}; };
    const Word now = of_bits(common(kPrBit), common(kSzBit));
    if (now == *into) return false;
    *into = now;
    return true;
}
bool meet(State* into, const State& other, std::vector<uint32_t>* lost) {
    bool changed = false;
    for (unsigned k = 0; k < kGiven; ++k) changed |= meet(&into->r[k], other.r[k], lost);
    for (size_t n = 0; n < into->stack.size();) {
        Slot& s = into->stack[n];
        const auto same = std::find_if(other.stack.begin(), other.stack.end(), [&](const Slot& o) { return o.value == s.value && o.pairs == s.pairs; });
        changed |= meet(&s.word, same == other.stack.end() ? Word{} : same->word, lost);
        if (s.word.kind == Word::unknown) into->stack.erase(into->stack.begin() + std::ptrdiff_t(n));
        else ++n;
    }
    return changed;
}

// ---- from a function to its caller
Word substitute(const Word& what, const State& s) {
    if (what.kind == Word::given) {
        Word w = add(s.r[what.of], number(what.value));
        for (int n = what.pairs; n != 0 && w.kind != Word::unknown; n += n < 0 ? 1 : -1) {
            // 4 more, or less, when SZ is set there: as far as a push goes, without the 4 that it always goes.
            const int way = n < 0 ? -1 : 1;
            w = add(further(w, s.sz(), way), number(uint32_t(-4 * way)));
        }
        return w;
    }
    if (what.kind != Word::bits) return what;
    std::array<Bit, 2> out;
    for (unsigned which : {kPrBit, kSzBit}) {
        const Bit b = what.bit[which];
        if (!b.known() || b.of == Bit::kNumber) { out[which] = b; continue; }
        const Bit there = s.r[b.of].at(which);
        out[which] = b.set ? opposite(there) : there;
    }
    return of_bits(out[kPrBit], out[kSzBit]);
}

}  // namespace nue::legacy::sh::recomp::modes
