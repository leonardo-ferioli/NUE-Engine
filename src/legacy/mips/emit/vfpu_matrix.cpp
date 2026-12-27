// Opcode 0x3C of the vector unit: matrices, vectors through a matrix, the products of three and four numbers, vrot.
//
//   bits 23-25: vmmul, vtfm2, vtfm3, vtfm4 (with one lane less in the size: vhtfm2, vhtfm3, vhtfm4), vmscl, vcrsp or vqmul, -, and 7: bits 21-22 are 1 for vrot, 0 for vmmov, vmidt, vmzero, vmone (bits 16-18)
#include "emit/vfpu.hpp"

namespace nue::legacy::mips::recomp::vfpu {

static bool put_matrix(Unit& u, const Instruction& i, const std::string& call, unsigned n, bool rounds) {
    u.line("{");
    if (rounds && chooses_rounding(u)) u.line("    const ops::vfpu::Nearest nearest_(ctx);");
    u.line("    const auto m_ = ops::vfpu::%s%s);", call.c_str(), prefix(u, i).c_str());
    for (unsigned k = 0; k < n; ++k) {
        ++u.indent;
        put(u, "m_.vector(" + std::to_string(k) + ")", ops::vfpu::vector_of(vd(i), k), n);
        --u.indent;
    }
    u.line("}");
    return true;
}

bool emit_matrix(Unit& u, const Instruction& i) {
    const unsigned n = size(i), which = i.word >> 23 & 7;
    const std::string count = std::to_string(n), s = get_matrix(vs(i), which >= 1 && which <= 3 ? which + 1 : n);
    switch (which) {
    case 0: return put_matrix(u, i, "vmmul(" + count + ", " + s + ", " + get_matrix(vt(i), n), n, false);
    case 1: case 2: case 3: {
        const unsigned rows = which + 1;
        if (n != rows && n + 1 != rows) return false;
        put(u, "ops::vfpu::vtfm(" + std::to_string(rows) + (n < rows ? ", true, " : ", false, ") + s + ", " + get(vt(i), rows) + prefix(u, i) + ")", vd(i), rows);
        return true;
    }
    case 4: return put_matrix(u, i, "vmscl(" + count + ", " + s + ", " + get(vt(i), 1) + ", " + std::to_string(vt(i) >> 5), n, true);
    case 5:
        if (n < 3) return false;
        put(u, std::string("ops::vfpu::") + (n == 3 ? "vcrsp(" : "vqmul(") + get(vs(i), n) + ", " + get(vt(i), n) + prefix(u, i) + ")", vd(i), n);
        return true;
    case 7: break;
    default: return false;
    }
    if ((i.word >> 21 & 3) == 1) {
        put(u, "ops::vfpu::vrot(" + count + ", " + get(vs(i), 1) + ", " + std::to_string(i.word >> 16 & 31) + ", " + std::to_string(ops::vfpu::lane_of(vs(i), vd(i), n)) + prefix(u, i) + ")", vd(i), n);
        return true;
    }
    if (i.word >> 21 & 3) return false;
    switch (i.word >> 16 & 7) {
    case 0: return put_matrix(u, i, "vmmov(" + count + ", " + s, n, false);
    case 3: return put_matrix(u, i, "vmidt(" + count, n, false);
    case 6: return put_matrix(u, i, "vmzero(" + count, n, false);
    case 7: return put_matrix(u, i, "vmone(" + count, n, false);
    default: return false;
    }
}

}  // namespace nue::legacy::mips::recomp::vfpu
