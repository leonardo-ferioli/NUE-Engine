// What is known in one place of a function, for kept.cpp: where registers point into the frame, which hold the number their caller left there, and what lies in the frame.
#pragma once
#include "passes/registers.hpp"

#include <algorithm>
#include <vector>

namespace nue::legacy::ppc::tool::passes {

// A number: known, the address `n` bytes above r1 as the function found it, or the condition register as mfcr read it, with the fields `n` (as in mtcrf).
struct Value {
    enum class Is : uint8_t { Unknown, Number, Frame, Conditions } is = Is::Unknown;
    int32_t n = 0;
    bool operator==(const Value&) const = default;
    bool frame() const { return is == Is::Frame; }
};
inline Value plus(Value a, int32_t n) {
    if (a.is != Value::Is::Number && a.is != Value::Is::Frame) return {};
    a.n = int32_t(uint32_t(a.n) + uint32_t(n));
    return a;
}
inline Value plus(const Value& a, const Value& b) { return b.is == Value::Is::Number ? plus(a, b.n) : a.is == Value::Is::Number ? plus(b, a.n) : Value{}; }

struct Slot {                           // a piece of the frame
    int32_t at = 0;
    uint32_t bytes = 0;
    Regs holds;                         // the registers whose caller's numbers lie there, or
    Value value;                        // what is known of it
    bool operator==(const Slot&) const = default;
    bool overlaps(int32_t from, uint32_t size) const { return int64_t(at) < int64_t(from) + size && int64_t(from) < int64_t(at) + bytes; }
};

struct State {
    Value r[32];
    Value chain;                        // the word at r1, which is the caller's r1: also when r1 itself was moved by a number nobody knows (alloca)
    Regs intact;                        // certainly as the caller left them
    Regs perhaps;                       // perhaps so
    uint32_t conditions = 0;            // general registers that perhaps hold what mfcr read
    std::vector<Slot> slots;            // by address; they do not overlap

    void forget(int32_t at, uint32_t bytes) { std::erase_if(slots, [&](const Slot& s) { return s.overlaps(at, bytes); }); }
    void put(const Slot& s) {
        forget(s.at, s.bytes);
        slots.insert(std::lower_bound(slots.begin(), slots.end(), s, [](const Slot& a, const Slot& b) { return a.at < b.at; }), s);
    }
    const Slot* find(int32_t at, uint32_t bytes) const {
        const auto s = std::lower_bound(slots.begin(), slots.end(), at, [](const Slot& a, int32_t b) { return a.at < b; });
        return s != slots.end() && s->at == at && s->bytes == bytes ? &*s : nullptr;
    }
    // Two ways come together here. True when this one knows less than before.
    bool join(const State& o) {
        bool less = false;
        const auto same = [&](Value& v, const Value& w) { if (v.is != Value::Is::Unknown && !(v == w)) { v = {}; less = true; } };
        for (size_t n = 0; n < 32; ++n) same(r[n], o.r[n]);
        same(chain, o.chain);
        less = less || !o.intact.holds(intact) || !perhaps.holds(o.perhaps) || (o.conditions & ~conditions) != 0;
        intact = intact & o.intact;
        perhaps |= o.perhaps;
        conditions |= o.conditions;
        less = std::erase_if(slots, [&](const Slot& s) { const Slot* there = o.find(s.at, s.bytes); return !there || !(*there == s); }) != 0 || less;
        return less;
    }
};

}  // namespace nue::legacy::ppc::tool::passes
