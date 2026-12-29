#include "a64/analyse/returns.hpp"
#include "a64/analyse/effect.hpp"

#include <array>

namespace nue::legacy::arm::tool::a64::find {
namespace {

// Where a value may have come from, over all the ways that lead to a place: one bit for each.
enum Origin : uint16_t {
    Link = 1,           // x30 as the function was entered with it
    Saved = 2,          // read from the frame, where x30 was put
    Skipped = 4,        // one of the two, and 4
    Skewed = 8,         // one of the two, and something else
    Frame = 16,         // made from sp
    Caller = 32,        // x29 of the caller
    Foreign = 64,       // read from memory that is not the frame
    Kept = 128,         // x19 to x28 as the function was entered with them
    Other = 256,
};
using Origins = std::array<uint16_t, 32>;                               // 31 is sp

constexpr uint16_t kReturn = Link | Saved | Skipped;

uint16_t moved(uint16_t from, int64_t by) {                             // from + by
    if (!by) return from;
    uint16_t out = from & (Frame | Caller | Foreign | Other);
    if (from & Kept) out |= Other;
    if (from & (Link | Saved)) out |= by == 4 ? Skipped : Skewed;
    if (from & (Skipped | Skewed)) out |= Skewed;
    return out;
}
uint16_t loaded(uint16_t base) {                                        // what an address of that kind leads to
    const bool frame = base & (Frame | Caller), other = base & ~(Frame | Caller);
    return uint16_t((frame ? Saved : 0) | (other || !frame ? Foreign : 0));
}
uint16_t as_stack(uint16_t from) { return from & Saved ? uint16_t((from & ~Saved) | Frame) : from; }          // sp from a value that was kept in the frame is a frame again

void step(Origins& o, uint32_t w) {
    const uint32_t d = w & 31, n = w >> 5 & 31, m = w >> 16 & 31;
    const auto of = [&o](uint32_t r) { return r == 31 ? uint16_t(Other) : o[r]; };
    if ((w & 0xFFE0FFE0) == 0xAA0003E0) {                               // mov xD, xM
        if (d != 31) o[d] = of(m);
        return;
    }
    if ((w & 0xBF000000) == 0x91000000) {                               // add, sub xD|sp, xN|sp, #n
        const int64_t v = int64_t(w >> 10 & 0xFFF) << (w >> 22 & 1 ? 12 : 0), by = w >> 30 & 1 ? -v : v;
        const uint16_t r = moved(o[n], by);
        o[d] = d == 31 ? as_stack(r) : r;
        return;
    }
    if ((w & 0xBFE00000) == 0x8B200000 || (w & 0xBF200000) == 0x8B000000) {           // add, sub with a register: an alloca
        const uint16_t x = (w >> 21 & 1) || n != 31 ? o[n] : uint16_t(Other), r = x & Frame ? uint16_t(Frame) : uint16_t(Other);
        if (d != 31 || (w >> 21 & 1)) o[d] = r;
        return;
    }
    if ((w & 0xFF800000) == 0x92000000) {                               // and xD|sp, xN, #m: a frame with an alignment of its own
        o[d] = of(n) & Frame ? uint16_t(Frame) : uint16_t(Other);
        return;
    }
    const Effect e = effect(w);
    if (e.memory == Effect::System && (e.writes >> 30 & 1)) {           // a call
        for (uint32_t r = 0; r < 19; ++r) o[r] = Other;
        o[30] = Other;
        return;
    }
    const uint16_t base = e.literal ? uint16_t(Other) : o[e.base];
    for (uint32_t r = 0; r < 32; ++r) if (e.writes >> r & 1 && !(e.moves && r == e.base)) o[r] = Other;
    if (e.memory == Effect::Load && !e.vector && e.bytes == 8 && !e.literal) {
        if (e.first != 31) o[e.first] = loaded(base);
        if (e.second != 31) o[e.second] = loaded(base);
    }
    if (e.moves && !(e.memory == Effect::Load && !e.vector && (e.first == e.base || e.second == e.base) && e.base != 31)) o[e.base] = moved(base, e.moves_by);
}

}  // namespace

Returns returns_of(const Code& code, const Graph& graph) {
    Returns out;
    const size_t count = graph.blocks.size();
    if (!count) return out;
    Origins entry, inside;                                              // inside: at a place that something else enters, with the frame made
    entry.fill(Other);
    inside.fill(Other);
    for (uint32_t r = 19; r < 29; ++r) entry[r] = Kept;
    entry[29] = Caller;
    entry[30] = Link;
    entry[31] = inside[31] = inside[29] = Frame;
    std::vector<Origins> in(count), after(count);
    std::vector<uint8_t> followed(count, 0);
    for (bool changed = true; changed;) {
        changed = false;
        for (size_t n = 0; n < count; ++n) {
            const Graph::Block& b = graph.blocks[n];
            Origins o{};
            bool any = false;
            const auto join = [&](const Origins& with) { for (size_t r = 0; r < 32; ++r) o[r] |= with[r]; any = true; };
            if (b.entered) join(b.first == graph.start ? entry : inside);
            for (const Graph::In& i : b.in) if (followed[i.block]) join(after[i.block]);
            if (followed[n]) join(in[n]);                               // it only grows, so this ends
            if (!any || (followed[n] && o == in[n])) continue;
            in[n] = o;
            followed[n] = 1;
            for (uint32_t offset = b.first; offset <= b.last; offset += 4) step(o, code.word(offset));
            after[n] = o;
            changed = true;
        }
    }

    bool link = false, stack = false, reads = false, plain = false, skipped = false;
    uint32_t kept = 0;
    for (size_t n = 0; n < count; ++n) {
        if (!followed[n]) continue;
        const Graph::Block& b = graph.blocks[n];
        Origins o = in[n];
        for (uint32_t offset = b.first; offset <= b.last; offset += 4) {
            const uint32_t w = code.word(offset);
            const Flow f = code.flow(offset);
            if (f == Flow::Return || f == Flow::Jump) {
                const uint32_t r = w >> 5 & 31;
                const uint16_t from = r == 31 ? uint16_t(Other) : o[r], back = from & kReturn, rest = from & ~kReturn;
                const bool like_ret = f == Flow::Return || r == 30;
                out.astray = out.astray || from & Skewed;
                Way way;
                if (back && !rest && (like_ret || !(back & Saved))) way = Way::Return;
                else if (back) way = Way::ReturnOrGo;
                else if (like_ret && rest == Foreign) way = Way::Go;
                else if (f == Flow::Return) way = Way::ReturnOrGo;
                else continue;                                          // a br like any other
                out.ways[offset] = way;
                out.goes = out.goes || way == Way::Go;
                out.comes_back = out.comes_back || way != Way::Go;
                skipped = skipped || back & Skipped;
                plain = plain || back & (Link | Saved) || (!back && way != Way::Go);
                continue;
            }
            if (f != Flow::Next) { step(o, w); continue; }
            const Effect e = effect(w);
            if (!e.vector && !e.literal && e.memory == Effect::Load && o[e.base] == Link) reads = true;
            if (!e.vector && !e.literal && e.memory == Effect::Store && e.bytes == 8 && !(o[e.base] & (Frame | Caller))) {
                for (const uint32_t r : {uint32_t(e.first), uint32_t(e.second)}) {
                    if (r == 31) continue;
                    link = link || o[r] == Link;
                    stack = stack || o[r] == Frame;
                    if (o[r] == Kept) kept |= uint32_t(1) << r;
                }
            }
            step(o, w);
        }
    }
    out.saves = link && stack && (kept & 0x1FF80000) == 0x1FF80000;     // all of x19 to x28
    out.over_word = reads && skipped && !plain;
    return out;
}

}  // namespace nue::legacy::arm::tool::a64::find
