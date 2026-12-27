// The tables of Hitachi's compiler (SHC) and of its library. All of them have a comparison before them.
//
//   switch          mov #N,r1 ; cmp/hs r1,r0 ; bt default ; shll r0 ; mov r0,r1 ; mova TABLE,r0 ; mov.w @(r0,r1),r0 ; braf r0          entries of 16 bits (or 32, with shll2 and mov.l) with their sign: the
//                                                                                                                                     distance from the braf + 4
//   library         mov #N,rB ; cmp/hs r0,rB ; bf default ; mov.l =TABLE,rT ; mov.l @(r0,rT),rJ ; jmp @rJ                              addresses; the index counts bytes and may be N itself
//   shift ladder    mov #N,rN ; cmp/ge rN,ri ; bt ... ; mov.l =TABLE,rT ; add ri,rT ; mov.b @rT,rT ; mov.l =BASE,rJ ; add rT,rJ ; jmp @rJ        signed bytes added to a base
//
// The shapes are the ones that `_switch`, `_abs_switch`, `_byte_switch` and `_byte_switch_offset` of saturn-recomp and saturnkit know (recomp/discover.py; notice in ../licenses/).
#include "analyse/tables.hpp"

namespace nue::legacy::sh::recomp::discovery {

bool hitachi_table(const TableContext& c, const Shape& s, FoundTable* out) {
    if (!s.reads || !s.steps.bounded || s.factor != 1) return false;
    const bool offsets = s.relative && s.base == s.jump + 4 && s.bits != 8 && (s.is_signed || s.bits == 32) && s.steps.step == s.bits / 8;
    const bool addresses = !s.relative && s.absolute() && s.steps.step == 4;
    const bool ladder = !s.relative && s.bits == 8 && s.is_signed && s.steps.step == 1 && c.map.fold(s.base) != c.map.fold(s.steps.first) && c.map.inside(c.map.fold(s.base));
    return (offsets || addresses || ladder) && read_entries(c, s, {}, out);
}

}  // namespace nue::legacy::sh::recomp::discovery
