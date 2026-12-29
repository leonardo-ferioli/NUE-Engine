// What makes a loop one that waits is taken from tools/spin_waits.py of valentderah/totk-pc-recomp b0bafd03e489, which has it from seedds/nxnative 6d34984 (MIT, Copyright (c) 2026
// Valiantsin Dzerakh, Copyright (c) 2026 seedds; licenses/totk-pc-recomp-MIT.txt). Written anew over the blocks of a function.
#include "a64/analyse/spins.hpp"
#include "a64/analyse/effect.hpp"

namespace nue::legacy::arm::tool::a64::find {
namespace {

constexpr uint32_t kLongest = 512;                                      // bytes

// The words [from, to] with a branch back at the end. Waiting is: at least one load; nothing stored, nobody called; and no register carries anything from one turn to the
// next, or the loop would get somewhere by itself (a search through a list, a counter). A load exclusive alone waits for a lock; with its store it is a retry.
bool waits(const Code& code, const Graph& graph, uint32_t from, uint32_t to) {
    uint32_t written = 0, before = 0;                                   // before: read while this turn has not written it
    bool loads = false, set = false, early = false;                     // the same for the flags
    for (uint32_t o = from; o <= to; o += 4) {
        if (!graph.reaches(o)) return false;
        const Flow f = code.flow(o);
        if (f != Flow::Next && f != Flow::Branch && f != Flow::Either) return false;
        const Effect e = effect(code.word(o));
        if (e.memory != Effect::None && e.memory != Effect::Load && e.memory != Effect::LoadExclusive) return false;
        if (e.vector && e.memory == Effect::None && (code.word(o) & 0x5F000000) != 0x1E000000) return false;      // vectors: more than waiting
        loads = loads || (e.memory != Effect::None && !e.literal);
        before |= e.reads & ~written;
        early = early || (e.reads_flags && !set);
        written |= e.writes;
        set = set || e.writes_flags;
    }
    return loads && !(before & written) && !(early && set);
}

}  // namespace

std::set<uint32_t> spins_of(const Code& code, const Graph& graph) {
    std::set<uint32_t> out;
    for (const Graph::Block& b : graph.blocks) {
        const Flow f = code.flow(b.last);
        if (f != Flow::Branch && f != Flow::Either) continue;
        const int64_t to = branch_target(b.last, code.word(b.last));
        if (to > int64_t(b.last) || b.last - to >= kLongest || !graph.reaches(to)) continue;
        if (waits(code, graph, uint32_t(to), b.last)) out.insert(b.last);
    }
    return out;
}

}  // namespace nue::legacy::arm::tool::a64::find
