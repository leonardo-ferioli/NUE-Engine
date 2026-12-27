// The PSP's vector unit. What each instruction gives is in ops/vfpu.hpp; ops_vfpu.md beside this folder says what the text looks like and what is different from the console.
#include "emit/vfpu.hpp"

#include "nue_legacy/mips/endian.hpp"

namespace nue::legacy::mips::recomp {
namespace vfpu {

std::string get(unsigned reg, unsigned n) {
    const ops::vfpu::Elements at = ops::vfpu::elements(reg, n);
    std::string text = "ops::vfpu::get(ctx";
    for (unsigned k = 0; k < n; ++k) text += ", " + std::to_string(at.e[k]);
    return text + ")";
}
std::string get_matrix(unsigned reg, unsigned n) {
    std::string text = "ops::vfpu::Matrix{{";
    for (unsigned k = 0; k < n; ++k) text += (k ? ", " : "") + get(ops::vfpu::vector_of(reg, k), n);
    return text + "}}";
}

static std::string put_text(const std::string& result, unsigned reg, unsigned n) {
    const ops::vfpu::Elements at = ops::vfpu::elements(reg, n);
    std::string text = "ops::vfpu::put(ctx, " + result;
    for (unsigned k = 0; k < n; ++k) text += ", " + std::to_string(at.e[k]);
    return text + ");";
}
void put(Unit& u, const std::string& result, unsigned reg, unsigned n) { u.line("%s", put_text(result, reg, n).c_str()); }

bool chooses_rounding(const Unit& u) {
    const ProgramSection& s = u.program.sections[u.function.section];
    for (uint32_t at = u.function.address - s.address, end = at + u.function.size; at + 4 <= end && size_t(at) + 4 <= s.bytes.size(); at += 4) {
        if ((load_guest<uint32_t, false>(s.bytes.data() + at) & 0xFFE0F800u) == 0x44C0F800u) return true;                       // ctc1 to register 31
    }
    return false;
}
void put_rounded(Unit& u, const std::string& result, unsigned reg, unsigned n) {
    if (chooses_rounding(u)) u.line("{ const ops::vfpu::Nearest nearest_(ctx); %s }", put_text(result, reg, n).c_str());
    else put(u, result, reg, n);
}

}  // namespace vfpu

bool emit_vfpu(Unit& u, const Instruction& i) {
    if (u.profile != Profile::allegrex) return false;
    switch (i.op()) {
    case 0x12: case 0x32: case 0x35: case 0x36: case 0x3A: case 0x3D: case 0x3E: return vfpu::emit_moves(u, i);
    case 0x18: case 0x19: case 0x1B: return vfpu::emit_vector(u, i);
    case 0x34: return vfpu::emit_moves(u, i) || vfpu::emit_vector(u, i);
    case 0x37: return vfpu::emit_prefix(u, i) || vfpu::emit_vector(u, i);
    case 0x3C: return vfpu::emit_matrix(u, i);
    case 0x3F:
        if (i.id != RABBITIZER_INSTR_ID_r4000allegrex_vnop) vfpu::forget_prefixes(u, i);                                      // vsync, vflush: there is nothing to wait for
        return true;
    default: return false;
    }
}

// bvf, bvt, bvfl, bvtl: a bit of what vcmp left. Bits 6 and 7 are never set.
bool condition_vfpu(Unit& u, const Instruction& i, std::string* out) {
    if (u.profile != Profile::allegrex || i.op() != 0x12 || i.rs() != 0x08) return false;
    *out = "(ctx.vfpu_control[3] >> " + std::to_string(i.rt() >> 2) + " & 1) " + (i.rt() & 1 ? "!=" : "==") + " 0";
    return true;
}

}  // namespace nue::legacy::mips::recomp
