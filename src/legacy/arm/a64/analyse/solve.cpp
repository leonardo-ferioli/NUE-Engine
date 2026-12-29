// Translated from valentderah/totk-pc-recomp b0bafd03e489, recomp/jumptables.py: Copyright (c) 2026 Valiantsin Dzerakh, MIT (licenses/totk-pc-recomp-MIT.txt). Added: tables of
// addresses that the loader writes, tables without a bound, minimums (cmp; csel), signed comparisons.
#include "a64/analyse/solve.hpp"

#include <algorithm>
#include <bit>

namespace nue::legacy::arm::tool::a64::find {

// ---- numbers
std::optional<uint64_t> Solver::number(Value v) {
    if (v->constant()) return v->value;
    if (v->valued == now_) return v->known ? std::optional<uint64_t>(v->memo) : std::nullopt;
    std::optional<uint64_t> r;
    switch (v->op) {
        case Op::Low: if (const auto x = number(v->x)) r = *x & ones(32); break;
        case Op::Zero: r = number(v->x); break;
        case Op::Sign: if (const auto x = number(v->x)) r = extended(*x & ones(32), 32); break;
        case Op::Add: case Op::Sub: case Op::And: case Op::Orr: case Op::Eor: case Op::Bic: case Op::Orn: case Op::Eon:
            if (const auto x = number(v->x)) if (const auto y = number(v->y)) r = apply(v->op, v->size, *x, *y);
            break;
        case Op::Lsl: case Op::Lsr: case Op::Asr: case Op::Ror: if (const auto x = number(v->x)) r = apply(v->op, v->size, *x, v->value); break;
        case Op::Narrow: if (const auto x = number(v->x)) r = (v->sign ? extended(*x & ones(v->a), v->a) : *x & ones(v->a)) & ones(v->size); break;
        case Op::Field: if (const auto x = number(v->x)) r = field(v->size, v->sign, v->a, v->b, *x & ones(v->size)); break;
        case Op::Insert: if (const auto x = number(v->x)) if (const auto y = number(v->y)) r = insert(v->size, v->a, v->b, *x, *y); break;
        case Op::Load:
            if (const auto at = number(v->x)) {
                if (const auto p = v->a == 8 ? memory_.pointer(*at) : std::nullopt) {
                    r = kImage + *p;
                    by_pointer_ = true;
                } else if (const auto m = memory_.constant(*at, v->a)) r = (v->sign ? extended(*m, v->a * 8) : *m) & ones(v->size);
                if (r) read_.push_back({*at, v->a});
            }
            break;
        case Op::Select: {
            std::vector<std::optional<Flags>> f;
            if (v->z->op >= Op::SetAdd) flags(v->z, f);
            if (f.size() == 1 && f[0]) r = number(holds(v->a, *f[0]) ? v->x : v->y);
            break;
        }
        default: break;
    }
    v->valued = now_;
    v->known = r.has_value();
    v->memo = r.value_or(0);
    return r;
}

bool Solver::holds(uint32_t condition, const Flags& f) {
    bool r = true;
    switch (condition >> 1) {
        case 0: r = f.z; break;
        case 1: r = f.c; break;
        case 2: r = f.n; break;
        case 3: r = f.v; break;
        case 4: r = f.c && !f.z; break;
        case 5: r = f.n == f.v; break;
        case 6: r = f.n == f.v && !f.z; break;
        default: return true;
    }
    return r != bool(condition & 1);
}
Solver::Flags Solver::set_flags(Op op, uint32_t size, uint64_t x, uint64_t y) {
    const uint32_t top = size - 1;
    x &= ones(size);
    y &= ones(size);
    if (op == Op::SetLogic) return {bool(x >> top & 1), x == 0, false, false};
    if (op == Op::SetAdd) {
        const uint64_t r = (x + y) & ones(size);
        return {bool(r >> top & 1), r == 0, r < x, bool((~(x ^ y) & (x ^ r)) >> top & 1)};
    }
    const uint64_t r = (x - y) & ones(size);
    return {bool(r >> top & 1), r == 0, x >= y, bool(((x ^ y) & (x ^ r)) >> top & 1)};
}
void Solver::flags(Value f, std::vector<std::optional<Flags>>& out) {
    if (!f) { out.push_back(std::nullopt); return; }
    if (f->op == Op::SetIf) {
        std::vector<std::optional<Flags>> before;
        flags(f->z, before);
        bool compares = false, fixed = false;
        for (const auto& b : before) {
            compares = compares || !b || holds(f->a, *b);
            fixed = fixed || !b || !holds(f->a, *b);
        }
        if (fixed) out.push_back(Flags{bool(f->b & 8), bool(f->b & 4), bool(f->b & 2), bool(f->b & 1)});
        if (!compares) return;
        const auto x = number(f->x), y = number(f->y);
        out.push_back(x && y ? std::optional<Flags>(set_flags(f->sign ? Op::SetAdd : Op::SetSub, f->size, *x, *y)) : std::nullopt);
        return;
    }
    const auto x = number(f->x), y = f->y ? number(f->y) : std::optional<uint64_t>(0);
    out.push_back(x && y ? std::optional<Flags>(set_flags(f->op, f->size, *x, *y)) : std::nullopt);
}
bool Solver::contradicted(const Condition& c) {
    if (c.kind == Condition::Flags) {
        std::vector<std::optional<Flags>> f;
        flags(c.what, f);
        return std::all_of(f.begin(), f.end(), [&](const auto& one) { return one && holds(c.number, *one) != c.holds; });
    }
    const auto v = number(c.what);
    if (!v) return false;
    return c.kind == Condition::Zero ? ((*v & ones(c.number)) == 0) != c.holds : bool(*v >> c.number & 1) != c.holds;
}

// ---- what bounds a value
bool Solver::never_negative(Value v, uint32_t size, const State& state) {
    for (const Condition& c : state.conditions) {
        if (c.kind == Condition::Bit && !c.holds && c.number == size - 1 && (c.what == v || (c.what->op == Op::Zero && c.what->x == v))) return true;
        if (c.kind != Condition::Flags || c.what->op != Op::SetSub || c.what->x != v || c.what->size != size || !c.what->y->constant()) continue;
        const uint32_t condition = c.holds ? c.number : c.number ^ 1;
        if ((condition == 10 || condition == 12) && !(c.what->y->value >> (size - 1) & 1)) return true;                                  // at least, or above, something positive
    }
    return false;
}
std::vector<Solver::Choice> Solver::bounds(const State& state) {
    enum { EQ = 0, HS = 2, LO = 3, HI = 8, LS = 9, GE = 10, LT = 11, GT = 12, LE = 13 };
    std::vector<Choice> out;
    const auto up_to = [](uint64_t count) { std::vector<uint64_t> v(count); for (uint64_t k = 0; k < count; ++k) v[k] = k; return v; };
    for (const Condition& c : state.conditions) {
        if (c.kind == Condition::Zero && c.holds && !c.what->constant()) out.push_back({c.what, {0}});
        if (c.kind != Condition::Flags) continue;
        Value f = c.what, x = f->x, y = f->y;
        if (f->op == Op::SetIf) {                                       // counts when the other outcome, the flags in the instruction, cannot lead here
            const Flags fixed{bool(f->b & 8), bool(f->b & 4), bool(f->b & 2), bool(f->b & 1)};
            if (f->sign || holds(c.number, fixed) == c.holds) continue;
        } else if (f->op != Op::SetSub) continue;
        uint32_t condition = c.holds ? c.number : c.number ^ 1;
        if (x->constant() && !y->constant()) {
            std::swap(x, y);
            switch (condition) {
                case HS: condition = LS; break;
                case LS: condition = HS; break;
                case HI: condition = LO; break;
                case LO: condition = HI; break;
                case GE: condition = LE; break;
                case LE: condition = GE; break;
                case GT: condition = LT; break;
                case LT: condition = GT; break;
                default: break;
            }
        }
        if (!y->constant() || x->constant()) continue;
        const uint64_t n = y->value;
        std::vector<uint64_t> values;
        if (condition == LS && n < kMostCases) values = up_to(n + 1);
        else if (condition == LO && n <= kMostCases) values = up_to(n);
        else if (condition == EQ) values = {n};
        else if ((condition == LE || condition == LT) && n < kMostCases && never_negative(x, f->size, state)) values = up_to(n + (condition == LE));
        if (!values.empty()) out.push_back({x->op == Op::Zero || x->op == Op::Sign ? x->x : x, std::move(values)});
    }
    return out;
}
// The values that something can have because of how it is made.
std::optional<std::vector<uint64_t>> Solver::shape(Value v, uint32_t depth) {
    if (depth > 12) return {};
    const auto sorted = [](std::vector<uint64_t> r) { std::sort(r.begin(), r.end()); r.erase(std::unique(r.begin(), r.end()), r.end()); return r; };
    const auto up_to = [](uint64_t count) { std::vector<uint64_t> r(count); for (uint64_t k = 0; k < count; ++k) r[k] = k; return r; };
    const auto part = [&](Value e) -> std::optional<std::vector<uint64_t>> {
        if (e->constant()) return std::vector<uint64_t>{e->value};
        return shape(e, depth + 1);
    };
    const auto each = [&](const std::optional<std::vector<uint64_t>>& from, const auto& f) -> std::optional<std::vector<uint64_t>> {
        if (!from) return {};
        std::vector<uint64_t> r;
        for (const uint64_t e : *from) r.push_back(f(e));
        return sorted(std::move(r));
    };
    switch (v->op) {
        case Op::And: {
            if (!v->y->constant() || std::popcount(v->y->value) > 10) return {};
            std::vector<uint64_t> r;
            const uint64_t m = v->y->value;
            for (uint64_t k = 0;;) { r.push_back(k); if (!(k = (k - m) & m)) return sorted(std::move(r)); }                               // every part of the mask
        }
        case Op::Field:
            if (v->sign) return {};
            if (v->a <= v->b) { if (v->b - v->a >= 10) return {}; return up_to(uint64_t(1) << (v->b - v->a + 1)); }
            if (v->b >= 8) return {};
            return each(up_to(uint64_t(1) << (v->b + 1)), [&](uint64_t e) { return e << (v->size - v->a) & ones(v->size); });
        case Op::Orr: case Op::Add: case Op::Eor: {
            const auto x = part(v->x), y = part(v->y);
            if (!x || !y || x->size() * y->size() > 256) return {};
            std::vector<uint64_t> r;
            for (const uint64_t a : *x) for (const uint64_t b : *y) r.push_back(apply(v->op, v->size, a, b));
            return sorted(std::move(r));
        }
        case Op::Lsr: if (v->value + 10 <= v->size) return {}; return up_to(uint64_t(1) << (v->size - v->value));
        case Op::Narrow: if (v->sign || v->a != 8 || !any_byte_) return {}; return up_to(256);
        case Op::Load: if (v->sign || v->a != 1 || !any_byte_) return {}; return up_to(256);
        case Op::Select: {
            // min(x, n): x, unless that is above n.
            const Value f = v->z;
            if (f->op == Op::SetSub && f->y->constant() && f->y->value < kMostCases) {
                const auto same = [&](Value e) { return e == f->x || (e->op == Op::Low && e->x == f->x) || (e->op == Op::Zero && e->x == f->x); };
                const uint64_t n = f->y->value;
                const bool first = same(v->x) && v->y->constant();
                if (first || (same(v->y) && v->x->constant())) {
                    const uint32_t when = first ? v->a : v->a ^ 1u;     // the condition under which it is x
                    if (when == 3 || when == 9) {
                        std::vector<uint64_t> r = up_to(n + (when == 9));
                        r.push_back(first ? v->y->value : v->x->value);
                        return sorted(std::move(r));
                    }
                }
            }
            const auto x = part(v->x), y = part(v->y);
            if (!x || !y || x->size() + y->size() > 256) return {};
            std::vector<uint64_t> r = *x;
            r.insert(r.end(), y->begin(), y->end());
            return sorted(std::move(r));
        }
        case Op::Zero: return shape(v->x, depth + 1);
        case Op::Low: return each(shape(v->x, depth + 1), [](uint64_t e) { return e & ones(32); });
        case Op::Lsl: return each(shape(v->x, depth + 1), [&](uint64_t e) { return e << v->value & ones(v->size); });
        case Op::OneOf: return *v->set;
        case Op::Insert: {
            const auto into = part(v->x);
            const uint32_t width = v->b >= v->a ? v->b - v->a + 1u : v->b + 1u, at = v->b >= v->a ? v->a : 0;
            if (!into || width > 4 || into->size() << width > 256) return {};
            std::vector<uint64_t> r;
            for (const uint64_t e : *into) for (uint64_t k = 0; k < uint64_t(1) << width; ++k) r.push_back(insert(v->size, v->a, v->b, e, k << at));
            return sorted(std::move(r));
        }
        default: return {};
    }
}

// ---- targets
// Candidates are values that a condition bounds and, by shape, values that cannot be more. One, two or three of them together have to give the target a number; what the
// conditions of the way contradict is left out.
std::optional<Places> Solver::solve(Value target, const State& state, bool by_shape) {
    const auto begin = [&] { now_ = pool_.next_evaluation(); };
    read_.clear();
    by_pointer_ = false;
    begin();
    if (const auto v = number(target)) return Places{{*v}, read_, by_pointer_};
    std::vector<Choice> choices = bounds(state);
    if (by_shape) {
        // A mask can allow far more than the table has: next to a comparison of something else it counts only when it allows no more than that.
        size_t most = kMostCases;
        for (const Choice& c : choices) if (c.values.size() > 1) most = std::min(most, c.values.size());
        std::vector<Value> loads, parts;
        pool_.visit(target, [&](Value v) { if (v->op == Op::Load) loads.push_back(v->x); });
        for (const Value l : loads) pool_.visit(l, [&](Value v) { if (!v->leaf() && v->op < Op::SetAdd) parts.push_back(v); });
        for (const Value p : parts) if (auto values = shape(p); values && values->size() <= most) choices.push_back({p, std::move(*values)});
    }
    std::stable_sort(choices.begin(), choices.end(), [](const Choice& a, const Choice& b) { return a.values.size() < b.values.size(); });
    std::vector<Choice> unique;
    for (Choice& c : choices) if (std::none_of(unique.begin(), unique.end(), [&](const Choice& u) { return u.what == c.what; })) unique.push_back(std::move(c));

    const auto attempt = [&](const std::vector<const Choice*>& chosen) -> std::optional<Places> {
        uint64_t size = 1;
        for (const Choice* const c : chosen) size *= c->values.size();
        if (size > kMostCases) return {};
        Places out;
        read_.clear();
        by_pointer_ = false;
        for (uint64_t n = 0; n < size; ++n) {
            budget_.spend(1);
            begin();
            uint64_t rest = n;
            for (const Choice* const c : chosen) { assume(c->what, c->values[rest % c->values.size()]); rest /= c->values.size(); }
            const size_t reads = read_.size();
            if (std::any_of(state.conditions.begin(), state.conditions.end(), [&](const Condition& c) { return contradicted(c); })) { read_.resize(reads); continue; }
            const auto v = number(target);
            if (!v) return {};
            out.at.insert(*v);
        }
        if (out.at.empty()) return {};
        out.read = read_;
        out.by_pointer = by_pointer_;
        return out;
    };
    const size_t few = std::min<size_t>(unique.size(), 8);
    for (const Choice& a : unique) if (auto r = attempt({&a})) return r;
    for (size_t a = 0; a < few; ++a) for (size_t b = a + 1; b < few; ++b) if (auto r = attempt({&unique[a], &unique[b]})) return r;
    for (size_t a = 0; a < few; ++a) for (size_t b = a + 1; b < few; ++b) for (size_t c = b + 1; c < few; ++c) if (auto r = attempt({&unique[a], &unique[b], &unique[c]})) return r;
    if (by_shape && target->op != Op::Load) {                           // no table: one of two places, or some step of an unrolled loop
        any_byte_ = false;                                              // 256 places in a row are a table that was not understood
        const auto steps = shape(target);
        any_byte_ = true;
        if (steps) {
            Places out;
            out.at.insert(steps->begin(), steps->end());
            return out;
        }
    }
    return {};
}

std::optional<Places> Solver::until(Value target, const std::set<uint64_t>& stops, const std::function<bool(uint64_t)>& sensible, uint32_t& bytes) {
    std::vector<Value> loads;
    pool_.visit(target, [&](Value v) { if (v->op == Op::Load) loads.push_back(v); });
    for (const Value l : loads) {
        if (l->x->op != Op::Add || !l->x->y->constant() || !memory_.inside(l->x->y->value)) continue;
        const uint64_t base = l->x->y->value;
        const Value index = l->x->x;                                    // already multiplied
        Places out;
        read_.clear();
        by_pointer_ = false;
        const auto end = stops.upper_bound(base);
        for (uint32_t k = 0; k < kMostCases; ++k) {
            const uint64_t at = base + uint64_t(k) * l->a;
            if (end != stops.end() && at >= *end) break;                // another table begins there
            budget_.spend(1);
            now_ = pool_.next_evaluation();
            assume(index, uint64_t(k) * l->a);
            const size_t reads = read_.size();
            const auto v = number(target);
            if (!v || !sensible(*v)) { read_.resize(reads); break; }
            out.at.insert(*v);
        }
        if (out.at.empty()) continue;
        out.read = read_;
        out.by_pointer = by_pointer_;
        bytes = l->a;
        return out;
    }
    return {};
}

}  // namespace nue::legacy::arm::tool::a64::find
