// A summary in the words of the place that calls: numbers for the registers it was written with.
#include "analyse/routine.hpp"

namespace nue::legacy::sm83::recomp {

Expression Caller::expression(const Expression& e, bool keep_index) const {
    Expression r;
    switch (e.base) {
        case Base::none: break;
        case Base::caller:
            if (behind_ >= 0) r.offset = uint16_t(behind_);
            else { r.scale = 1; r.index = mixed(fresh_at(site_), 0xCA11); }            // the return address of whoever called this routine
            break;
        case Base::bc: r = state_.pair(reg::b); break;
        case Base::de: r = state_.pair(reg::d); break;
        case Base::hl: r = state_.pair(reg::h); break;
    }
    r.offset = uint16_t(r.offset + e.offset);
    if (e.scale == 0) return r;

    Expression index;
    index.scale = 1;
    index.index = e.index;
    if (e.index >= 1 && e.index <= kEntryRegisters) {
        const Value& v = state_.r[e.index - 1];
        if (!keep_index) {
            if (v.kind == Value::Kind::low) index = v.e;
            else index.index = index_of(v);
        }
    } else index.index = mixed(e.index, fresh_at(site_));          // unknown there, and another unknown for every caller
    if (e.scale == 1) return sum(r, index);
    if (index.number()) index.offset = uint16_t(index.offset * e.scale);
    else if (index.base != Base::none || index.offset || index.scale * e.scale > 128) {
        index.index = hash(half(index, false));
        index.offset = 0;
        index.base = Base::none;
        index.scale = e.scale;
    } else index.scale = uint8_t(index.scale * e.scale);
    return sum(r, index);
}

Value Caller::value(const Value& v, bool keep_index) const {
    if (v.kind == Value::Kind::kept || v.number()) return v;
    if (v.kind == Value::Kind::loaded) {
        const Expression e = expression(v.e, keep_index);
        if (v.e.offset >= 0x8000 && v.e.base == Base::none && v.bank == 1) return v;                       // read after somebody unknown had written: not what is in the cell here
        Sight s{sight_.rom, {sight_.bank[0], sight_.bank[1]}, sight_.fresh};
        if (v.bank != kCallersBank && v.e.base == Base::none && v.e.offset >= 0x4000 && v.e.offset < 0x8000) s.bank[1] = v.bank;          // the routine had selected it by itself
        return load(s, state_, e);
    }
    // A register that was not touched is what it is here, whether its pair makes an address or not.
    const uint32_t name = index_of(v);
    if (name >= 1 && name <= kEntryRegisters) return state_.r[name - 1];
    return half(expression(v.e, keep_index), v.kind == Value::Kind::high);
}

State Caller::outcome(const State& s) const {
    State x = state_;
    for (unsigned n = 0; n < x.r.size(); ++n) if (n != 6) x.r[n] = value(s.r[n]);
    x.carry = -1;
    x.ime = s.ime == kKept ? state_.ime : s.ime;
    if (s.forgot) x.cells.clear();
    for (const Cell& c : s.cells) {
        const Value v = value(c.value);
        // What is in memory, and nobody knows it, is not worth one of the few places.
        if (v.kind == Value::Kind::loaded && v.e.number() && v.e.offset == c.address) std::erase_if(x.cells, [&](const Cell& own) { return own.address == c.address; });
        else x.store(c.address, v);
    }

    // The mapper. A bank that comes out of memory at the end is the one from before, put back: programs keep the number of the present bank there. If the caller does not know the cell, or runs from the window itself, it
    // is taken for unchanged.
    bool changed = false;
    std::array<Value, 3> mapper = state_.mapper;
    for (unsigned n = 0; n < mapper.size(); ++n) {
        const Value& m = s.mapper[n];
        if (m.kind == Value::Kind::kept) continue;
        const Value v = value(m);
        const bool restored = m.kind == Value::Kind::loaded && m.e.number() && m.e.offset >= 0x8000;
        if (restored && (!v.number() || site_.window == 1)) continue;
        mapper[n] = v;
        changed = true;
    }
    if (changed) {
        x.mapper = mapper;
        x.several.clear();
    }
    return x;
}

}  // namespace nue::legacy::sm83::recomp
