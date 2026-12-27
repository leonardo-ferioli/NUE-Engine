#include "a32/analyse/values.hpp"

#include <algorithm>
#include <functional>
#include <utility>
#include <vector>

namespace nue::legacy::arm::tool::a32 {
namespace {
constexpr uint32_t kLargest = 64;       // expressions in one value
constexpr size_t kChoices = 8;
using Kind = Expr::Kind;
}  // namespace

uint32_t compute(Kind kind, uint32_t a, uint32_t b) {
    const uint32_t n = b & 0xFF, turn = b & 31;
    switch (kind) {
        case Kind::Add: return a + b;
        case Kind::Sub: return a - b;
        case Kind::And: return a & b;
        case Kind::Or: return a | b;
        case Kind::Xor: return a ^ b;
        case Kind::Lsl: return n < 32 ? a << n : 0;
        case Kind::Lsr: return n < 32 ? a >> n : 0;
        case Kind::Asr: return uint32_t(int32_t(a) >> (n < 32 ? n : 31));
        case Kind::Ror: return turn ? a >> turn | a << (32 - turn) : a;
        default: return 0;
    }
}

size_t Pool::Hash::operator()(const Expr& e) const {
    uint64_t h = e.value * 0x9E3779B97F4A7C15ull ^ uint64_t(e.kind) << 8 ^ uint64_t(e.bytes) << 16 ^ uint64_t(e.sign) << 24;
    for (const Expr* const p : {e.a, e.b}) h = (h ^ h >> 29) * 0xBF58476D1CE4E5B9ull + std::hash<const Expr*>()(p);
    return size_t(h ^ h >> 32);
}
bool Pool::Same::operator()(const Expr& x, const Expr& y) const {
    return x.kind == y.kind && x.bytes == y.bytes && x.sign == y.sign && x.value == y.value && x.a == y.a && x.b == y.b;
}

Value Pool::constant(uint32_t v, bool place) {
    Expr e;
    e.value = v | uint64_t(place) << 32;
    return keep(e);
}
Value Pool::leaf(Origin origin, uint32_t at, int reg) {
    Expr e;
    e.kind = Kind::Leaf;
    e.value = uint64_t(origin) << 40 | uint64_t(reg & 0xFF) << 32 | at;
    return keep(e);
}
Value Pool::load(Value address, uint32_t bytes, bool sign) {
    if (!address || address->size >= kLargest) return nullptr;
    Expr e;
    e.kind = Kind::Load;
    e.bytes = uint8_t(bytes);
    e.sign = sign;
    e.size = uint16_t(address->size + 1);
    e.a = address;
    return keep(e);
}

Value Pool::make(Kind kind, Value a, Value b) {
    if (!a || !b) return nullptr;
    if (a->constant() && b->constant()) {
        const bool place = kind == Kind::Sub ? a->place() && !b->place() : a->place() || (kind <= Kind::Xor && b->place());
        return constant(compute(kind, a->number(), b->number()), place);
    }
    if (kind <= Kind::Xor && kind != Kind::Sub && (a->constant() || (!b->constant() && std::less<Value>()(b, a)))) std::swap(a, b);      // a constant stands last
    if (b->constant()) {
        const uint32_t n = b->number();
        if (kind == Kind::Sub) return make(Kind::Add, a, constant(0u - n));
        if (kind == Kind::And && n == 0) return constant(0);
        if (kind == Kind::And ? n == ~0u : n == 0) return a;                                    // nothing happens, whatever else it is
        if ((kind == Kind::Add || kind == Kind::And) && a->kind == kind && a->b->constant()) return make(kind, a->a, make(kind, a->b, b));
    } else if (a == b) {
        if (kind == Kind::Add) return make(Kind::Lsl, a, constant(1));
        if (kind == Kind::Sub || kind == Kind::Xor) return constant(0);
        if (kind == Kind::And || kind == Kind::Or) return a;
    }
    if (a->size + b->size >= int(kLargest)) return nullptr;
    Expr e;
    e.kind = kind;
    e.size = uint16_t(a->size + b->size + 1);
    e.a = a;
    e.b = b;
    return keep(e);
}

// A chain of its constants in rising order: Choice(Choice(1, 2), 3).
Value Pool::choice(Value a, Value b) {
    std::vector<Value> all;
    for (Value v : {a, b}) {
        for (; v && v->kind == Kind::Choice; v = v->a) all.push_back(v->b);
        if (!v || !v->constant()) return nullptr;
        all.push_back(v);
    }
    std::sort(all.begin(), all.end(), [](Value x, Value y) { return x->value < y->value; });
    all.erase(std::unique(all.begin(), all.end()), all.end());
    if (all.size() > kChoices) return nullptr;
    Value v = all[0];
    for (size_t i = 1; i < all.size(); ++i) {
        Expr e;
        e.kind = Kind::Choice;
        e.size = uint16_t(i + 1);
        e.a = v;
        e.b = all[i];
        v = keep(e);
    }
    return v;
}

}  // namespace nue::legacy::arm::tool::a32
