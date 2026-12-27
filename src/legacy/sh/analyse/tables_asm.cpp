// What assembly language does, where nobody promises a comparison.
//
//   words, relative      mov.l =T,r1 ; mov.w @(r0,r1),r0 ; add r1,r0 ; jmp @r0 (or jsr)         a 68000 program's `jmp table(pc,d0.w)` translated. The first entry can lie up to two bytes behind the address that is
//                                                                                              read from (a counter of states that begins at 2). The handlers follow the table, so the first of them ends it
//   addresses            mov.l =T,r1 ; mov.l @(r0,r1),r2 ; add #-4,r0 ; jmp @r2                 a block copy that is entered part of the way through: as long as the words name code near the jump
//   records              and #M,r0 ; shll2 r0 ; mov r0,r1 ; mova T,r0 ; add r1,r0 ; mov.l @r0+,r3 ; mov.l @r0,r4 ; jmp @r3        an address and what goes with it; the mask says how many
//   runs of bra          and #M,r0 ; shll2 r0 ; braf r0 ; nop ; bra a ; nop ; bra b ; nop ...  no table: the places are braf + 4 + 4 * index, and what is there is code
//   straight code        mova T,r0 ; add r1,r0 ; jmp @r0  or  braf r1                          an unrolled loop entered in the middle
//
// After `_relative_word_switch`, `_branch_table_switch`, `_record_switch`, `_mova_base` and the second half of `_abs_switch` of saturn-recomp and saturnkit (recomp/discover.py; notice in ../licenses/). For the last
// shape see FoundTable::open: a jump that stays unresolved can land on any instruction of its function.
#include "analyse/tables.hpp"

#include <algorithm>

namespace nue::legacy::sh::recomp::discovery {

static constexpr uint32_t kNear = 0x1000;                        // what a `bra` could reach

static bool words(const TableContext& c, Shape s, FoundTable* out) {
    if (s.bits != 16 || s.relative || s.factor != 1 || s.steps.bounded) return false;
    const uint32_t before = s.base - s.steps.first;
    if (before > 2 || (before & 1)) return false;
    s.steps.first = s.base;                                      // the word at the address that is added is the first entry
    Rules rules;
    rules.least = 1;
    rules.ahead = true;
    FoundTable t;
    if (!read_entries(c, s, rules, &t)) return false;
    // It has to end at its first handler. If it ended at something else, what was read was no table.
    const uint32_t end = t.spans[0].address + t.spans[0].size;
    if (std::find(t.targets.begin(), t.targets.end(), end) == t.targets.end() && t.reads.size() < 2) return false;
    *out = std::move(t);
    return true;
}

static bool addresses(const TableContext& c, const Shape& s, FoundTable* out) {
    if (!s.absolute() || s.relative || s.steps.bounded || s.steps.step != 4) return false;
    Rules rules;
    rules.within = kNear;
    rules.least = 2;
    return read_entries(c, s, rules, out);
}

static bool records(const TableContext& c, const Shape& s, FoundTable* out) {
    return s.absolute() && !s.relative && s.steps.bounded && int32_t(s.steps.step) > 4 && read_entries(c, s, {}, out);
}

static bool is_branch_and_nop(const TableContext& c, uint32_t a) { return c.map.at(a).op == Op::bra && c.map.at(a + 2).op == Op::nop && leads_to_code(c, a); }

static bool places(const TableContext& c, const Shape& s, FoundTable* out) {
    FoundTable t;
    if (s.steps.bounded) {
        for (uint32_t v : s.steps.values) {
            const uint32_t to = c.map.fold(v);
            if (!leads_to_code(c, to) || v - to != s.steps.first - c.map.fold(s.steps.first)) return false;
            if (std::find(t.targets.begin(), t.targets.end(), to) == t.targets.end()) t.targets.push_back(to);
        }
        t.view = s.steps.first - c.map.fold(s.steps.first);
        *out = std::move(t);
        return !out->targets.empty();
    }
    const uint32_t base = c.map.fold(s.steps.first);
    while (t.targets.size() < 1024 && is_branch_and_nop(c, base + 4 * uint32_t(t.targets.size()))) t.targets.push_back(base + 4 * uint32_t(t.targets.size()));
    if (t.targets.size() < 2) return false;
    t.view = s.steps.first - base;
    *out = std::move(t);
    return true;
}

bool asm_table(const TableContext& c, const Shape& s, FoundTable* out) {
    if (s.reads) return words(c, s, out) || addresses(c, s, out) || records(c, s, out);
    if (places(c, s, out)) return true;
    // Somewhere into code that begins at a place that is known. For a braf with an index that says nothing this is the instruction behind its slot.
    const uint32_t base = c.map.fold(s.steps.first), away = base > s.jump ? base - s.jump : s.jump - base;
    if (away > kNear || !leads_to_code(c, base)) return false;
    FoundTable t;
    t.open = true;
    t.targets.push_back(base);
    t.view = s.steps.first - base;
    *out = std::move(t);
    return true;
}

}  // namespace nue::legacy::sh::recomp::discovery
