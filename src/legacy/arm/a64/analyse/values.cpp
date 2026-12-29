// Translated from valentderah/totk-pc-recomp b0bafd03e489, recomp/jumptables.py: Copyright (c) 2026 Valiantsin Dzerakh, MIT (licenses/totk-pc-recomp-MIT.txt).
#include "a64/analyse/values.hpp"

#include <algorithm>

namespace nue::legacy::arm::tool::a64::find {

uint64_t apply(Op op, uint32_t size, uint64_t x, uint64_t y) {
    const uint64_t m = ones(size);
    switch (op) {
        case Op::Add: return (x + y) & m;
        case Op::Sub: return (x - y) & m;
        case Op::And: return x & y & m;
        case Op::Orr: return (x | y) & m;
        case Op::Eor: return (x ^ y) & m;
        case Op::Bic: return x & ~y & m;
        case Op::Orn: return (x | ~y) & m;
        case Op::Eon: return (x ^ ~y) & m;
        case Op::Lsl: return (x << y) & m;                                                  // y is below size
        case Op::Lsr: return (x & m) >> y;
        case Op::Asr: return uint64_t(int64_t(extended(x & m, size)) >> y) & m;
        case Op::Ror: return y ? ((x & m) >> y | x << (size - y)) & m : x & m;
        default: return 0;
    }
}
uint64_t field(uint32_t size, bool sign, uint32_t immr, uint32_t imms, uint64_t v) {
    if (imms >= immr) {
        const uint32_t width = imms - immr + 1;
        const uint64_t f = v >> immr & ones(width);
        return (sign ? extended(f, width) : f) & ones(size);
    }
    const uint64_t f = v & ones(imms + 1);
    return (sign ? extended(f, imms + 1) : f) << (size - immr) & ones(size);
}
uint64_t insert(uint32_t size, uint32_t immr, uint32_t imms, uint64_t into, uint64_t v) {
    if (imms >= immr) {
        const uint64_t m = ones(imms - immr + 1);
        return ((into & ~m) | (v >> immr & m)) & ones(size);
    }
    const uint32_t at = size - immr;
    const uint64_t m = ones(imms + 1) << at;
    return ((into & ~m) | (v << at & m)) & ones(size);
}

// ---- shared nodes
size_t Pool::Hash::operator()(Value n) const {
    uint64_t h = uint64_t(n->op) | uint64_t(n->size) << 8 | uint64_t(n->a) << 16 | uint64_t(n->b) << 24 | uint64_t(n->sign) << 32;
    const auto mix = [&h](uint64_t v) { h = (h ^ v) * 0x9E3779B97F4A7C15; h ^= h >> 29; };
    mix(n->value);
    mix(uint64_t(reinterpret_cast<uintptr_t>(n->x)));
    mix(uint64_t(reinterpret_cast<uintptr_t>(n->y)));
    mix(uint64_t(reinterpret_cast<uintptr_t>(n->z)));
    if (n->set) for (const uint64_t v : *n->set) mix(v);
    return size_t(h);
}
bool Pool::Same::operator()(Value a, Value b) const {
    return a->op == b->op && a->size == b->size && a->a == b->a && a->b == b->b && a->sign == b->sign && a->value == b->value && a->x == b->x && a->y == b->y && a->z == b->z &&
           (a->set == b->set || (a->set && b->set && *a->set == *b->set));
}
Value Pool::share(Node n) {
    if (const auto it = known_.find(&n); it != known_.end()) return *it;
    for (const Value k : {n.x, n.y, n.z}) if (k && k->depth >= n.depth) n.depth = uint16_t(k->depth + 1);
    if (n.depth > 200 && n.op < Op::SetAdd) {                                               // a long calculation: only what it is not matters any more
        const Value u = unknown();
        return n.size == 32 ? low(u) : u;
    }
    if (n.set) { sets_.push_back(*n.set); n.set = &sets_.back(); }
    nodes_.push_back(n);
    known_.insert(&nodes_.back());
    return &nodes_.back();
}
void Pool::clear() {
    if (known_.bucket_count() > 4096) known_ = decltype(known_)();                                        // emptying one costs as much as it ever held
    else known_.clear();
    nodes_.clear();
    sets_.clear();
    visits_ = evaluations_ = 0;
    unknowns_ = 0;
}

// ---- expressions in their one form
Value Pool::low(Value e) {
    if (e->constant()) return constant(e->value, 32);
    if (e->op == Op::Zero || e->op == Op::Sign) return e->x;
    if (e->op == Op::OneOf && e->set->back() <= ones(32)) return e;
    if (e->op == Op::NamedLow || e->op == Op::Low) return e;
    Node n;
    n.op = Op::Low;
    n.size = 32;
    n.x = e;
    return share(n);
}
Value Pool::zero(Value e) {
    if (e->constant() || e->op == Op::OneOf || e->op == Op::Zero) return e;
    Node n;
    n.op = Op::Zero;
    n.x = e;
    return share(n);
}
Value Pool::sign(Value e) {
    if (e->constant()) return constant(extended(e->value & ones(32), 32));
    Node n;
    n.op = Op::Sign;
    n.x = e;
    return share(n);
}
Value Pool::binary(Op op, uint32_t size, Value x, Value y) {
    if (x->constant() && y->constant()) return constant(apply(op, size, x->value, y->value), size);
    const uint64_t m = ones(size);
    if ((op == Op::Add || op == Op::Orr || op == Op::Eor || op == Op::And) && x->constant()) std::swap(x, y);       // a constant stands second
    if (op == Op::Sub && y->constant()) { op = Op::Add; y = constant(0 - y->value, size); }
    if (y->constant()) {
        const uint64_t v = y->value & m;
        if (v == 0 && (op == Op::Add || op == Op::Orr || op == Op::Eor)) return x;
        if (op == Op::And && size == 64 && v == ones(32)) return zero(low(x));
        if (op == Op::And && size == 64 && v < ones(32)) return zero(binary(Op::And, 32, low(x), y));
        if (op == Op::And && v == m) return x;
        if (op == Op::Add && x->op == Op::Add && x->size == size && x->y->constant()) return binary(Op::Add, size, x->x, constant(x->y->value + v, size));
    }
    Node n;
    n.op = op;
    n.size = uint8_t(size);
    n.x = x;
    n.y = y;
    return share(n);
}
Value Pool::shift(Op op, uint32_t size, Value x, uint32_t by) {
    by %= size;
    if (!by) return x;
    if (x->constant()) return constant(apply(op, size, x->value, by), size);
    Node n;
    n.op = op;
    n.size = uint8_t(size);
    n.value = by;
    n.x = x;
    return share(n);
}
Value Pool::bits(uint32_t size, bool sign_, uint32_t immr, uint32_t imms, Value x) {
    if (x->constant()) return constant(field(size, sign_, immr, imms, x->value & ones(size)), size);
    if (immr == 0 && imms == 31 && size == 64) return sign_ ? sign(low(x)) : zero(low(x));
    if (imms == size - 1) return shift(sign_ ? Op::Asr : Op::Lsr, size, x, immr);
    if (!sign_ && imms + 1 == immr) return shift(Op::Lsl, size, x, size - immr);
    if (!sign_ && immr == 0) return binary(Op::And, size, x, constant(ones(imms + 1)));
    if (!sign_ && size == 64 && immr <= imms && imms < 32) return zero(bits(32, false, immr, imms, low(x)));
    Node n;
    n.op = Op::Field;
    n.size = uint8_t(size);
    n.sign = sign_;
    n.a = uint8_t(immr);
    n.b = uint8_t(imms);
    n.x = x;
    return share(n);
}
Value Pool::inserted(uint32_t size, uint32_t immr, uint32_t imms, Value into, Value x) {
    if (into->constant() && x->constant()) return constant(insert(size, immr, imms, into->value, x->value), size);
    Node n;
    n.op = Op::Insert;
    n.size = uint8_t(size);
    n.a = uint8_t(immr);
    n.b = uint8_t(imms);
    n.x = into;
    n.y = x;
    return share(n);
}
Value Pool::extend(Value e, uint32_t option, uint32_t size) {
    switch (option & 7) {
        case 3: case 7: return size == 64 ? e : low(e);
        case 2: return size == 64 ? zero(low(e)) : low(e);
        case 6: return size == 64 ? sign(low(e)) : low(e);
        default: return narrow((option & 3) == 0 ? 8 : 16, option >= 4, size, low(e));
    }
}
Value Pool::narrow(uint32_t bits_, bool sign_, uint32_t size, Value x) {
    if (x->constant()) {
        const uint64_t v = x->value & ones(bits_);
        return constant(sign_ ? extended(v, bits_) : v, size);
    }
    Node n;
    n.op = Op::Narrow;
    n.size = uint8_t(size);
    n.a = uint8_t(bits_);
    n.sign = sign_;
    n.x = x;
    return share(n);
}
Value Pool::load(uint32_t bytes, bool sign_, uint32_t size, Value address, uint32_t epoch) {
    Node n;
    n.op = Op::Load;
    n.size = uint8_t(size);
    n.a = uint8_t(bytes);
    n.sign = sign_;
    n.value = epoch;
    n.x = address;
    return share(n);
}
Value Pool::select(uint32_t size, Value x, Value y, uint32_t condition, Value flags_) {
    if (x == y) return x;
    Node n;
    n.op = Op::Select;
    n.size = uint8_t(size);
    n.a = uint8_t(condition);
    n.x = x;
    n.y = y;
    n.z = flags_;
    return share(n);
}
Value Pool::one_of(uint32_t r, std::vector<uint64_t> values) {
    std::sort(values.begin(), values.end());
    values.erase(std::unique(values.begin(), values.end()), values.end());
    if (values.size() == 1) return constant(values[0]);
    Node n;
    n.op = Op::OneOf;
    n.a = uint8_t(r);
    n.set = &values;
    return share(n);
}
Value Pool::flags(Op op, uint32_t size, Value x, Value y) {
    Node n;
    n.op = op;
    n.size = uint8_t(size);
    n.x = x;
    n.y = y;
    return share(n);
}
Value Pool::flags_if(uint32_t size, Value x, Value y, bool add, uint32_t condition, uint32_t nzcv, Value before) {
    Node n;
    n.op = Op::SetIf;
    n.size = uint8_t(size);
    n.sign = add;
    n.a = uint8_t(condition);
    n.b = uint8_t(nzcv);
    n.x = x;
    n.y = y;
    n.z = before;
    return share(n);
}

std::string shown(Value v) {
    static constexpr const char* kNames[] = {"", "", "", "", "", "lo", "zx", "sx", "+", "-", "&", "|", "^", "&~", "|~", "^~", "<<", ">>", ">>>", "ror"};
    if (!v) return "?";
    if (v->depth > 12) return "...";
    switch (v->op) {
        case Op::Const: return v->value >= kImage && v->value < kImage + 0x100000000 ? fmt::format("image+0x{:X}", v->value - kImage) : fmt::format("0x{:X}", v->value);
        case Op::Entry: return fmt::format("r{}", v->value);
        case Op::Unknown: return fmt::format("?{}", v->value);
        case Op::Named: case Op::NamedLow: return fmt::format("{}{}@{:X}", v->op == Op::Named ? "x" : "w", v->a, v->value);
        case Op::Low: case Op::Zero: case Op::Sign: return fmt::format("{}({})", kNames[size_t(v->op)], shown(v->x));
        case Op::Lsl: case Op::Lsr: case Op::Asr: case Op::Ror: return fmt::format("({} {} {})", shown(v->x), kNames[size_t(v->op)], v->value);
        case Op::Narrow: return fmt::format("{}{}({})", v->sign ? "s" : "u", v->a, shown(v->x));
        case Op::Field: return fmt::format("{}bfm({}, {}, {})", v->sign ? "s" : "u", shown(v->x), v->a, v->b);
        case Op::Insert: return fmt::format("bfm({}, {}, {}, {})", shown(v->x), shown(v->y), v->a, v->b);
        case Op::Load: return fmt::format("{}{}[{}]", v->sign ? "s" : "u", v->a * 8, shown(v->x));
        case Op::Select: return fmt::format("({} ?{} {})", shown(v->x), v->a, shown(v->y));
        case Op::OneOf: return fmt::format("one of {}", v->set->size());
        case Op::SetAdd: case Op::SetSub: case Op::SetLogic: case Op::SetIf: return "flags";
        default: return fmt::format("({} {} {})", shown(v->x), kNames[size_t(v->op)], shown(v->y));
    }
}

}  // namespace nue::legacy::arm::tool::a64::find
