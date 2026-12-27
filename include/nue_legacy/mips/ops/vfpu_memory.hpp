// Quads in memory: the lanes of lv.q and sv.q, and the two halves of an unaligned one, lvl.q and lvr.q, svl.q and svr.q. The names say which end of the quad they reach: with a quad at p (a multiple of 4),
//   lvl.q C000, 12(p)   lvr.q C000, 0(p)
// load it whole. `at` is the address, `quad` the aligned 16 bytes that it lies in. The loads write every lane that they load, whatever a prefix says, and leave the prefix waiting.
#pragma once

#include "nue_legacy/mips/ops/vfpu_lanes.hpp"

namespace nue::legacy::mips::ops::vfpu {

inline Lanes lanes_of(const Reg128& quad) { Lanes v; std::memcpy(&v, &quad, sizeof v); return v; }
inline Reg128 quad_of(Lanes v) { Reg128 quad; std::memcpy(&quad, &v, sizeof quad); return quad; }
inline Result loaded(const Reg128& quad) { return {lanes_of(quad), 0}; }

// The words from the start of the quad up to `at`: they are the upper lanes of the vector.
inline Result lvl(const Reg128& quad, uint32_t at) {
    const unsigned word = at >> 2 & 3;
    const Lanes from = lanes_of(quad);
    Lanes d = {0, 0, 0, 0};
    for (unsigned k = 0; k <= word; ++k) d[3 - word + k] = from[k];
    return {d, (1u << (3 - word)) - 1};
}
// The words from `at` to the end of the quad: the lower lanes.
inline Result lvr(const Reg128& quad, uint32_t at) {
    const unsigned word = at >> 2 & 3;
    const Lanes from = lanes_of(quad);
    Lanes d = {0, 0, 0, 0};
    for (unsigned k = word; k < 4; ++k) d[k - word] = from[k];
    return {d, 15u & ~((1u << (4 - word)) - 1)};
}
// `store(address, word)` for each word that is written, and nothing for the others.
template <class Store> inline void svl(Lanes v, uint32_t at, Store&& store) {
    const unsigned word = at >> 2 & 3;
    for (unsigned k = 0; k <= word; ++k) store((at & ~15u) + 4 * k, bits(v[3 - word + k]));
}
template <class Store> inline void svr(Lanes v, uint32_t at, Store&& store) {
    const unsigned word = at >> 2 & 3;
    for (unsigned k = word; k < 4; ++k) store((at & ~15u) + 4 * k, bits(v[k - word]));
}

}  // namespace nue::legacy::mips::ops::vfpu
