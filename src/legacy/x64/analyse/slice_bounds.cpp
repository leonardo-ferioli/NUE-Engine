// How large a value can be when it is used to pick an entry of a jump table (slice.h).
//
// The answer comes from the ways that lead to the use, backwards: a compare and its branch, a mask, a shift, a field cut out, a clamp. The first of them on a
// way ends it, and the largest over all ways counts. One way with nothing on it, and there is no answer.
#include "slice.h"

#include <algorithm>
#include <set>
#include <tuple>

namespace nue::x64recomp {
namespace {

constexpr unsigned kDeepest = 12;
constexpr size_t kMostStates = 50000;

uint64_t ones(unsigned bits) { return bits >= 64 ? ~uint64_t(0) : (uint64_t(1) << bits) - 1; }

enum class Test : uint8_t { Other, Below, NotBelow, BelowEqual, Above, Equal, NotEqual };

Test test_of(ZydisMnemonic m) {
    switch (m) {
    case ZYDIS_MNEMONIC_JB: case ZYDIS_MNEMONIC_CMOVB: return Test::Below;
    case ZYDIS_MNEMONIC_JNB: case ZYDIS_MNEMONIC_CMOVNB: return Test::NotBelow;
    case ZYDIS_MNEMONIC_JBE: case ZYDIS_MNEMONIC_CMOVBE: return Test::BelowEqual;
    case ZYDIS_MNEMONIC_JNBE: case ZYDIS_MNEMONIC_CMOVNBE: return Test::Above;
    case ZYDIS_MNEMONIC_JZ: case ZYDIS_MNEMONIC_CMOVZ: return Test::Equal;
    case ZYDIS_MNEMONIC_JNZ: case ZYDIS_MNEMONIC_CMOVNZ: return Test::NotEqual;
    default: return Test::Other;
    }
}

Test opposite(Test t) {
    switch (t) {
    case Test::Below: return Test::NotBelow;
    case Test::NotBelow: return Test::Below;
    case Test::BelowEqual: return Test::Above;
    case Test::Above: return Test::BelowEqual;
    case Test::Equal: return Test::NotEqual;
    case Test::NotEqual: return Test::Equal;
    default: return t;
    }
}

bool is_cmov(ZydisMnemonic m) { return m >= ZYDIS_MNEMONIC_CMOVB && m <= ZYDIS_MNEMONIC_CMOVZ; }

bool extends_sign(const Decoded& d) {
    return d.is(ZYDIS_MNEMONIC_MOVSX) || d.is(ZYDIS_MNEMONIC_MOVSXD) || d.is(ZYDIS_MNEMONIC_CDQE) || d.is(ZYDIS_MNEMONIC_CWDE);
}

}  // namespace

// The largest value of the low `bits` bits for which they are the whole value of `place`. 0: what is above them can be anything.
uint64_t Slice::widest(const Place& place, size_t step, unsigned bits, unsigned depth) const {
    if (place.bits <= bits) return ones(place.bits);
    std::vector<size_t> found;
    if (depth >= kDeepest || !writers(place, step, found)) return 0;
    uint64_t result = ones(bits);
    for (const size_t w : found) {
        const Decoded d = code(w);
        const Place to = place_of(d, 0), from = copied_from(w, place);
        const bool whole = to.same(place) && to.kind == Place::Register && to.bits == 32 && bits >= 32;      // a write of 32 bits clears the upper half
        if (from && from.bits > bits) {
            result = std::min(result, widest(from, w, bits, depth + 1));
            if (extends_sign(d)) result = std::min(result, ones(from.bits - 1u));
        } else if (from) {
            if (extends_sign(d) && !whole) result = std::min(result, ones(bits - 1));
        } else if (d.is(ZYDIS_MNEMONIC_MOVZX) && to.same(place) && to.bits >= 32 && d.operands[1].size <= bits) {            // an element of an array
            result = std::min(result, ones(d.operands[1].size));
        } else if (!whole) {
            const auto limit = limit_of_result(w, place, depth);
            if (!limit || *limit > ones(bits)) return 0;
        }
    }
    return result;
}

// The instruction `writer` puts a value into `place` that is at most this, whatever it works on.
std::optional<uint64_t> Slice::limit_of_result(size_t writer, const Place& place, unsigned depth) const {
    const Decoded d = code(writer);
    const Place to = place_of(d, 0);
    if (!to.same(place) || (place.bits > to.bits && (to.kind == Place::Memory || to.bits < 32))) return std::nullopt;
    const auto operand = [&](unsigned i) -> std::optional<uint64_t> {
        if (i >= d.info.operand_count_visible) return std::nullopt;
        return d.operands[i].type == ZYDIS_OPERAND_TYPE_IMMEDIATE ? std::optional<uint64_t>(d.operands[i].imm.value.u) : number(place_of(d, i), writer);
    };
    const uint64_t all = ones(to.bits);
    switch (d.info.mnemonic) {
    case ZYDIS_MNEMONIC_MOV: case ZYDIS_MNEMONIC_XOR: case ZYDIS_MNEMONIC_SUB:
        if (d.is(ZYDIS_MNEMONIC_MOV) ? d.operands[1].type == ZYDIS_OPERAND_TYPE_IMMEDIATE : place_of(d, 1).same(to))
            return d.is(ZYDIS_MNEMONIC_MOV) ? d.operands[1].imm.value.u & ones(std::min(to.bits, place.bits)) : 0;
        return std::nullopt;
    case ZYDIS_MNEMONIC_AND: {
        const auto mask = operand(1);
        if (!mask || (*mask & all) == all) return std::nullopt;
        return *mask & all;
    }
    case ZYDIS_MNEMONIC_SHR: {
        const auto count = operand(1);
        const uint64_t by = count ? *count & (to.bits == 64 ? 63 : 31) : 0;
        if (by == 0) return std::nullopt;
        // The upper bits of a byte that was read: movzx ecx, byte ptr [..]; shr ecx, 6 is one of four.
        for (const unsigned bits : {8u, 16u})
            if (const uint64_t most = bits < to.bits ? widest(to, writer, bits, depth + 4) : 0) return most >> by;
        return all >> by;
    }
    case ZYDIS_MNEMONIC_BEXTR: {
        const auto control = operand(2);
        const uint64_t length = control ? *control >> 8 & 0xFF : 64;
        return length >= to.bits ? std::nullopt : std::optional<uint64_t>(ones(static_cast<unsigned>(length)));
    }
    case ZYDIS_MNEMONIC_MOVMSKPS: return 15;
    case ZYDIS_MNEMONIC_MOVMSKPD: return 3;
    case ZYDIS_MNEMONIC_POPCNT: case ZYDIS_MNEMONIC_LZCNT: case ZYDIS_MNEMONIC_TZCNT: return to.bits;
    default: break;
    }
    if (d.info.meta.category == ZYDIS_CATEGORY_SETCC) return 1;
    return std::nullopt;
}

// `reader`, a jump or a move under a condition, finds its condition true (`holds`) or false: how large `place` can be then, by the compare that set the flags.
std::optional<uint64_t> Slice::limit_where(size_t reader, bool holds, Place place) const {
    Test test = test_of(code(reader).info.mnemonic);
    if (!holds) test = opposite(test);
    if (test == Test::Other || test == Test::NotBelow || test == Test::Above || test == Test::NotEqual || !place) return std::nullopt;
    // Back to the compare, the value through the moves in between.
    uint64_t cap = ~uint64_t(0);
    size_t compare = kNoStep;
    for (size_t at = reader, i = 0; compare == kNoStep; ++i) {
        if (i == 64 || first_[at + 1] - first_[at] != 1 || steps_[at].rva == function_.rva) return std::nullopt;
        at = edges_[first_[at]].from;
        if (writes(at, place)) {
            const Place from = copied_from(at, place);
            if (!from) return std::nullopt;
            if (extends_sign(code(at)) && from.bits < place.bits) cap = std::min(cap, ones(from.bits - 1u));
            place = from;
        }
        if (effects(at).flags) compare = at;
    }
    const Decoded d = code(compare);
    const bool subtracts = d.is(ZYDIS_MNEMONIC_CMP) || d.is(ZYDIS_MNEMONIC_SUB);
    if (!subtracts && !(d.is(ZYDIS_MNEMONIC_TEST) && test == Test::Equal)) return std::nullopt;
    const Place value = place_of(d, 0);
    if (!value) return std::nullopt;
    const uint64_t all = ones(value.bits);
    std::optional<uint64_t> with;
    if (d.operands[1].type == ZYDIS_OPERAND_TYPE_IMMEDIATE) with = d.operands[1].imm.value.u & all;
    else if (place_of(d, 1).same(value)) with = subtracts ? 0 : all;
    else if (const auto n = number(place_of(d, 1), compare)) with = *n & all;
    if (!with || !same_value(value, place, compare)) return std::nullopt;
    uint64_t limit = *with;
    if (!subtracts) limit = all & ~*with;                                          // test x, mask; jz: none of these bits
    else if (test == Test::Below) limit = limit == 0 ? 0 : limit - 1;
    if (place.bits <= value.bits) limit = std::min(limit, ones(place.bits));
    else if (limit > widest(place, compare, value.bits, 0)) return std::nullopt;
    return limit > cap ? std::nullopt : std::optional<uint64_t>(limit);
}

Bound Slice::bound(const Place& place, size_t step) const {
    struct State { size_t step; Place place; uint64_t cap; };         // `cap`: above this a widening that keeps the sign made something else of it
    std::set<std::tuple<size_t, uint8_t, uint8_t, uint16_t, int64_t, uint64_t>> seen;
    std::vector<State> open;
    Bound result{true, true, 0};
    const auto go = [&](size_t at, const Place& p, uint64_t cap) {
        if (seen.emplace(at, p.kind, p.number, p.bits, p.displacement, cap).second) open.push_back({at, p, cap});
    };
    const auto limited = [&](const std::optional<uint64_t>& limit, uint64_t cap) {
        if (!limit || *limit > cap) return false;
        result.most = std::max(result.most, *limit);
        return true;
    };
    const auto by_width = [&](unsigned bits, uint64_t cap) {          // nothing on this way: a byte still has 256 values
        if (bits > 8 || !limited(ones(bits), cap)) return false;
        result.checked = false;
        return true;
    };
    if (!place) return {};
    go(step, place, ~uint64_t(0));
    while (!open.empty()) {
        if (seen.size() > kMostStates) return {};
        const State s = open.back();
        open.pop_back();
        if ((first_[s.step] == first_[s.step + 1] || steps_[s.step].rva == function_.rva) && !by_width(s.place.bits, s.cap)) return {};
        for (uint32_t e = first_[s.step]; e != first_[s.step + 1]; ++e) {
            const size_t from = edges_[e].from;
            if (steps_[from].flow == Flow::Branch && limited(limit_where(from, edges_[e].jumped, s.place), s.cap)) continue;
            if (!writes(from, s.place)) { go(from, s.place, s.cap); continue; }
            if (const Place source = copied_from(from, s.place)) {
                const uint64_t cap = extends_sign(code(from)) && source.bits < s.place.bits ? ones(source.bits - 1u) : ~uint64_t(0);
                go(from, source, std::min(cap, s.cap));
                continue;
            }
            if (limited(limit_of_result(from, s.place), s.cap)) continue;
            const Decoded d = code(from);
            if (is_cmov(d.info.mnemonic) && place_of(d, 0).same(s.place)) {        // the one or the other, each with what the condition says of it
                bool both = true;
                for (const unsigned which : {0u, 1u}) {
                    Place p = place_of(d, which);
                    p.bits = std::min(p.bits, s.place.bits);
                    if (!p) both = false;
                    else if (!limited(limit_where(from, which == 1, p), s.cap)) go(from, p, s.cap);
                }
                if (both) continue;
                return {};
            }
            const bool byte = d.is(ZYDIS_MNEMONIC_MOVZX) && place_of(d, 0).same(s.place) && d.operands[1].size == 8 && place_of(d, 0).bits >= 32;
            if (!by_width(byte ? 8 : s.place.bits, s.cap)) return {};
        }
    }
    return result;
}

}  // namespace nue::x64recomp
