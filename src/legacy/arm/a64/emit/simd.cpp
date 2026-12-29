// Advanced SIMD and crypto: the group is a folder, simd/, with a file for each kind of instruction. Its README.md has the whole list.
#include "a64/emit/simd/simd.hpp"

namespace nue::legacy::arm::tool::a64 {
namespace simd {

bool emit_lanes(Writer& w, const Insn& i, std::span<const Lanes> table) {
    const Lanes* row = nullptr;
    const bool scalar = one_lane(i);
    for (const Lanes& r : table) if ((scalar ? r.scalar : r.vector).is(i)) { row = &r; break; }
    if (!row) return false;
    const uint32_t size = i.bits(23, 22);
    if (!((scalar ? row->scalar_sizes : row->sizes) >> size & 1)) return w.refuse(i, kNoSize), true;
    if (size == 3 && !scalar && !full(i)) return w.refuse(i, kNoPair), true;
    const std::string d = v(rd(i)), n = v(rn(i)), m = v(rm(i));
    std::string operands = row->context ? "c, " : "";
    switch (row->operands) {
        case Operands::N: operands += n; break;
        case Operands::NM: operands += n + ", " + m; break;
        case Operands::DN: operands += d + ", " + n; break;
        case Operands::DNM: operands += d + ", " + n + ", " + m; break;
        case Operands::NZero: operands += n + ", 0"; break;
        case Operands::ZeroN: operands += "0, " + n; break;
    }
    w.line("{} = a64_{}{}({});", d, row->name, shape(i, row->sign, size), operands);
    return true;
}

}  // namespace simd

bool emit_simd(Writer& w, const Insn& i) {
    using namespace simd;
    return emit_structures(w, i) || emit_moves(w, i) || emit_immediates(w, i) || emit_bits(w, i) || emit_integers(w, i) || emit_shifts(w, i) || emit_widening(w, i) ||
           emit_saturating(w, i) || emit_numbers(w, i) || emit_conversions(w, i) || emit_elements(w, i) || emit_across(w, i) || emit_tables(w, i) || emit_crypto(w, i) || emit_absent(w, i);
}

}  // namespace nue::legacy::arm::tool::a64
