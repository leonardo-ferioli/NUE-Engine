// The tables of GCC (`casesi`). The table follows the jump, or the pool that follows the jump, and `mova` names it.
//
//   mov #N,r1 ; cmp/hi r1,r0 ; bt default ; mova TABLE,r0 ; mov.b @(r0,r2),r2 ; [extu.b r2,r2] ; braf r2            distance from the braf + 4, 8 or 16 bits, with a sign unless an extu follows
//   ... mova TABLE,r0 ; mov.w @(r0,r1),r1 ; add r1,r0 ; jmp @r0                                                     distance from the table itself (before the SH-2 there was no braf; still made by -m1 code)
//   ... mov.l @(r0,r1),r1 ; jmp @r1                                                                                 addresses, for functions too long for 16 bits
//
// The comparison can lie before a `bra` that a far default needs (`bf/s near ; bra default ; near:`), and the jump itself can stand behind a pool, reached by a `bra`: values are followed through both. Without a
// comparison the table still has an end, the first of its targets. After `_mova_switch` of saturn-recomp and saturnkit (recomp/discover.py; notice in ../licenses/).
#include "analyse/tables.hpp"

namespace nue::legacy::sh::recomp::discovery {

bool gcc_table(const TableContext& c, const Shape& s, FoundTable* out) {
    if (!s.reads || s.factor != 1 || int32_t(s.steps.step) <= 0) return false;
    const bool from_jump = s.relative && s.base == s.jump + 4;
    const bool from_table = !s.relative && s.bits != 32 && s.base == s.steps.first;
    if (!from_jump && !from_table && !(s.absolute() && !s.relative)) return false;
    if (s.steps.bounded) return read_entries(c, s, {}, out);
    if (s.absolute()) return false;                              // addresses with no comparison: tables_asm.cpp, which wants more of them
    Rules rules;
    rules.least = 2;
    return read_entries(c, s, rules, out);
}

}  // namespace nue::legacy::sh::recomp::discovery
