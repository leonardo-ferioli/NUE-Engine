// The compressed exception tables of __CxxFrameHandler4 (unwind_msvc.hpp), which the compiler writes since 2019: the content of version 3, in numbers of 1 to
// 5 bytes and with a byte in front that says which fields follow. What changed besides the size: a catch block has tables of its own, a destructor and the
// place of its object stand where version 3 has a small block, the code of a function can be in several pieces, and a catch block returns the number of the
// place where the function goes on.
//
// Nothing in the data says that it is version 4, so every number is checked: also a handler of another kind can stand here, with data that means something
// else.
#include "unwind_msvc.hpp"

#include <algorithm>
#include <iterator>

namespace nue::legacy::x64::msvc {
namespace {

enum : uint32_t { kIsCatch = 0x01, kSeparated = 0x02, kBlockFlags = 0x04, kStates = 0x08, kTries = 0x10, kOnlyCxx = 0x20, kNoExcept = 0x40, kUnknown = 0x80 };
enum : uint32_t { kAdjectives = 0x01, kType = 0x02, kObject = 0x04, kPlacesAreRvas = 0x08, kClauseUnknown = 0xC0 };

// What leaving a state runs, and how many bytes before this entry the one of the next state is. Before the first entry: no state is left.
bool read_states(const Span& image, uint32_t rva, std::vector<State>& out) {
    Cursor c(image, rva);
    const uint32_t count = c.number();
    if (!c.good || count > image.bytes) return false;
    std::vector<uint64_t> entries;                                                             // where each one starts
    const uint64_t first = c.at();
    for (uint32_t i = 0; i < count; ++i) {
        const uint64_t here = c.at();
        const uint32_t head = c.number(), kind = head & 3, back = head >> 2;
        State s;
        if (kind) s.function = c.take<uint32_t>();
        if (kind == 1 || kind == 2) s.object = int32_t(c.number());
        s.kind = kind == 0 ? State::Kind::Nothing : kind == 1 ? State::Kind::Object : kind == 2 ? State::Kind::Pointer : State::Kind::Block;
        if (!c.good || !back || (kind && !image.has(s.function))) return false;
        if (here >= first + back) {                                                            // else it stays -1
            const auto next = std::lower_bound(entries.begin(), entries.end(), here - back);
            if (next == entries.end() || *next != here - back) return false;
            s.next = int32_t(next - entries.begin());
        }
        entries.push_back(here);
        out.push_back(s);
    }
    return true;
}

// Which state counts at a place: a list of steps through the code, each with the state from there on.
bool read_place(const Function& f, uint32_t rva, bool separated, uint32_t states, int32_t& state) {
    uint32_t begin = f.start;
    if (separated) {                                                                           // a list for each piece of the function
        Cursor c(f.image, rva);
        rva = 0;
        for (uint32_t left = c.number(); left && c.good; --left) {
            const uint32_t piece = c.take<uint32_t>(), list = c.take<uint32_t>();
            if (piece == f.begin) { begin = piece; rva = list; }
        }
        if (!c.good) return false;
        if (!rva) return true;                                                                 // nothing in this piece has a state
    }
    Cursor c(f.image, rva);
    uint64_t from = begin;
    for (uint32_t left = c.number(); left && c.good; --left) {
        from += c.number();
        const uint32_t above = c.number();                                                     // one more than the state: the first is -1
        if (above > std::max(states, 1u) || !f.image.has(from)) return false;
        if (from > f.place) break;
        state = int32_t(std::min(above, states)) - 1;                                          // without a list of states nothing hangs on it
    }
    return c.good;
}

bool read_clauses(const Function& f, uint32_t rva, std::vector<Clause>& out) {
    Cursor c(f.image, rva);
    for (uint32_t left = c.number(); left && c.good; --left) {
        Clause k;
        const uint32_t head = c.take<uint8_t>();
        k.places = head >> 4 & 3;
        if ((head & kClauseUnknown) || k.places > std::size(k.place)) return false;
        if (head & kAdjectives) k.adjectives = c.number();
        if (head & kType) k.type = c.take<uint32_t>();
        if (head & kObject) k.object = int32_t(c.number());
        k.block = c.take<uint32_t>();
        for (uint32_t i = 0; i < k.places; ++i) k.place[i] = f.image.base + (head & kPlacesAreRvas ? c.take<uint32_t>() : f.start + c.number());
        if (!c.good || !f.image.has(k.block) || !f.image.has(k.type)) return false;
        out.push_back(k);
    }
    return c.good;
}

}  // namespace

bool read_tables4(const Function& f, CxxTables& out) {
    out = {};
    Cursor c(f.image, load<uint32_t>(f.image.base + f.data));
    const uint32_t head = c.take<uint8_t>();
    if (!c.good || (head & kUnknown)) return false;
    if (head & kBlockFlags) c.number();                                                        // for the compiler's own optimiser
    const uint32_t states = head & kStates ? c.take<uint32_t>() : 0, tries = head & kTries ? c.take<uint32_t>() : 0, places = c.take<uint32_t>();
    const uint32_t frame = head & kIsCatch ? c.number() : 0;
    if (!c.good || ((head & kStates) && !read_states(f.image, states, out.states))) return false;
    if (!read_place(f, places, head & kSeparated, uint32_t(out.states.size()), out.state)) return false;
    if (head & kTries) {
        Cursor t(f.image, tries);
        for (uint32_t left = t.number(); left && t.good; --left) {
            Try block;
            const uint32_t low = t.number(), high = t.number(), last = t.number(), clauses = t.take<uint32_t>();
            if (!t.good || low > high || high >= last || last >= out.states.size() || !read_clauses(f, clauses, block.clauses)) return false;
            block.low = int32_t(low);
            block.high = int32_t(high);
            out.tries.push_back(std::move(block));
        }
        if (!t.good) return false;
    }
    out.catch_block = head & kIsCatch;
    out.cxx_only = head & kOnlyCxx;
    out.no_except = head & kNoExcept;
    out.frame = out.catch_block ? load<uint64_t>(f.establisher + frame) : f.establisher;       // the address of the function's frame is in the block's
    return true;
}

}  // namespace nue::legacy::x64::msvc
