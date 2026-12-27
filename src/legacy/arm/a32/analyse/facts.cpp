// Conditions: what the flags say about the value that was compared, and how many numbers are left for it. The bound of a jump table is nothing else.
#include "a32/analyse/state.hpp"

#include <algorithm>

namespace nue::legacy::arm::tool::a32 {
namespace {
using Kind = Expr::Kind;
constexpr size_t kFacts = 32;

constexpr bool condition_holds(uint32_t cond, uint32_t nzcv) {
    const bool n = nzcv >> 3 & 1, z = nzcv >> 2 & 1, c = nzcv >> 1 & 1, v = nzcv & 1;
    switch (cond) {
        case 0: return z;
        case 1: return !z;
        case 2: return c;
        case 3: return !c;
        case 4: return n;
        case 5: return !n;
        case 6: return v;
        case 7: return !v;
        case 8: return c && !z;
        case 9: return !c || z;
        case 10: return n == v;
        case 11: return n != v;
        case 12: return !z && n == v;
        case 13: return z || n != v;
        default: return true;
    }
}
constexpr std::array<uint16_t, 16> kMasks = [] {
    std::array<uint16_t, 16> masks{};
    for (uint32_t cond = 0; cond < 16; ++cond) for (uint32_t f = 0; f < 16; ++f) if (condition_holds(cond, f)) masks[cond] = uint16_t(masks[cond] | 1u << f);
    return masks;
}();
}  // namespace

uint16_t condition_mask(uint32_t cond) { return kMasks[cond & 15]; }

// ---- ranges
void Bounds::settle() {
    for (int pass = 0; pass < 2; ++pass) {
        if (low > high || least > most) return;
        if ((low ^ high) >> 31 == 0) { least = std::max(least, int32_t(low)); most = std::min(most, int32_t(high)); }               // all of one sign
        if (least > most) return;
        if ((least ^ most) >= 0) { low = std::max(low, uint32_t(least)); high = std::min(high, uint32_t(most)); }
    }
}
void Bounds::meet(const Bounds& o) {
    low = std::max(low, o.low);
    high = std::min(high, o.high);
    least = std::max(least, o.least);
    most = std::min(most, o.most);
    settle();
}
void Bounds::join(const Bounds& o) {
    low = std::min(low, o.low);
    high = std::max(high, o.high);
    least = std::min(least, o.least);
    most = std::max(most, o.most);
}
uint64_t Bounds::count() const {
    if (low > high || least > most) return 0;
    return std::min(uint64_t(high) - low, uint64_t(int64_t(most) - least)) + 1;
}
uint32_t Bounds::start() const { return uint64_t(high) - low <= uint64_t(int64_t(most) - least) ? low : uint32_t(least); }

Bounds Machine::range(const State& s, Value v) const {
    Bounds r;
    const bool by_constant = v->b && v->b->constant();
    const uint32_t n = by_constant ? v->b->number() : 0;
    switch (v->kind) {
        case Kind::Constant: r.low = r.high = v->number(); break;
        case Kind::And: if (by_constant) r.high = n; break;
        case Kind::Lsr: if (by_constant) { r = range(s, v->a); r = Bounds{compute(Kind::Lsr, r.low, n), compute(Kind::Lsr, r.high, n), INT32_MIN, INT32_MAX}; } break;
        case Kind::Asr: if (by_constant) { r = range(s, v->a); r = Bounds{0, ~0u, int32_t(compute(Kind::Asr, uint32_t(r.least), n)), int32_t(compute(Kind::Asr, uint32_t(r.most), n))}; } break;
        case Kind::Lsl:
            if (by_constant && n < 32) if (const Bounds x = range(s, v->a); x.high <= ~0u >> n) { r.low = x.low << n; r.high = x.high << n; }
            break;
        case Kind::Add:
            if (by_constant) {
                const Bounds x = range(s, v->a);
                const int64_t add = int32_t(n);
                // As a number with a sign it does not go round: `cmp r0, #5; bgt; subs r1, r0, #2; addpl pc, ...` leaves 0 to 3, whatever r0 was.
                if (add > -0x10000 && add < 0x10000) { r.least = int32_t(std::clamp<int64_t>(x.least + add, INT32_MIN, INT32_MAX)); r.most = int32_t(std::clamp<int64_t>(x.most + add, INT32_MIN, INT32_MAX)); }
                if (x.low + add >= 0 && x.high + add <= int64_t(0xFFFFFFFF)) { r.low = uint32_t(x.low + add); r.high = uint32_t(x.high + add); }
            }
            break;
        case Kind::Load:
            if (v->bytes == 4) break;
            if (v->sign) { r.least = v->bytes == 1 ? INT8_MIN : INT16_MIN; r.most = v->bytes == 1 ? INT8_MAX : INT16_MAX; }
            else r.high = v->bytes == 1 ? 0xFF : 0xFFFF;
            break;
        default: break;
    }
    r.settle();
    for (const Fact& f : s.facts) if (f.value == v) r.meet(f.range);
    return r;
}

// ---- conditions
Holds Machine::holds(const State& s, uint32_t cond) const {
    const uint16_t yes = condition_mask(cond);
    return !(s.possible & yes) ? Holds::Never : !(s.possible & ~yes) ? Holds::Always : Holds::Maybe;
}
void Machine::fact(State& s, Value v, const Bounds& r) {
    if (v->constant()) return;
    auto known = std::find_if(s.facts.begin(), s.facts.end(), [&](const Fact& f) { return f.value == v; });
    if (known == s.facts.end()) {
        if (s.facts.size() == kFacts) s.facts.erase(s.facts.begin());
        known = s.facts.insert(s.facts.end(), Fact{v, Bounds{}});
    }
    known->range.meet(r);
    // `adds r1, r0, #3; cmp r1, #8` says as much about r0, and an address made from r1 has r0 and one constant in it.
    if (v->kind != Kind::Add || !v->b->constant()) return;
    const Bounds all = range(s, v);
    const int64_t add = int32_t(v->b->number()), least = all.least - add, most = all.most - add;
    if (all.count() > 0x10000 || least < INT32_MIN || most > INT32_MAX) return;
    Bounds other;
    other.least = int32_t(least);
    other.most = int32_t(most);
    fact(s, v->a, other);
}
void Machine::assume(State& s, uint32_t cond) {
    if (cond >= kAlways) return;
    s.possible = uint16_t(s.possible & condition_mask(cond));
    const Flags f = s.flags;
    Bounds r;
    if (f.result && cond == 4) { r.most = -1; fact(s, f.result, r); return; }
    if (f.result && cond == 5) { r.least = 0; fact(s, f.result, r); return; }
    if (f.result && cond == 0) { r.low = r.high = 0; fact(s, f.result, r); }
    Value v = f.a, n = f.b;
    if (!v || !n) return;
    if (!n->constant()) {                                                           // cmp #5, r0: the same comparison from the other side
        static constexpr uint8_t kMirrored[] = {0, 1, 9, 8, 14, 14, 14, 14, 3, 2, 13, 12, 11, 10};
        if (!v->constant()) return;
        std::swap(v, n);
        cond = kMirrored[cond];
    }
    const uint32_t k = n->number();
    const int32_t signed_k = int32_t(k);
    r = Bounds{};
    switch (cond) {
        case 0: r.low = r.high = k; break;
        case 2: r.low = k; break;
        case 3: if (k == 0) return; r.high = k - 1; break;
        case 8: if (k == ~0u) return; r.low = k + 1; break;
        case 9: r.high = k; break;
        case 10: r.least = signed_k; break;
        case 11: if (signed_k == INT32_MIN) return; r.most = signed_k - 1; break;
        case 12: if (signed_k == INT32_MAX) return; r.least = signed_k + 1; break;
        case 13: r.most = signed_k; break;
        default: return;                                                            // not equal, or about V alone: nothing that is a range
    }
    fact(s, v, r);
}

}  // namespace nue::legacy::arm::tool::a32
