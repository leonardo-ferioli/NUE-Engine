// The PSP's vector unit: opcodes to groups, the prefixes, the moves between its registers, its control registers and the general ones. The recompiler's side: emit/vfpu.cpp, vfpu_prefix.cpp, vfpu_memory.cpp. Loads and
// stores: coprocessors.hpp; bvf and bvt: flow.hpp.
#include "vector.hpp"

namespace nue::legacy::mips::interp {

namespace {

uint8_t of_single(unsigned reg) { return unit::elements(reg, 1).e[0]; }

// mfv, mfvc, mtv, mtvc. vsync2 is mfvc of a register that does not exist
bool general_moves(Frame<AllegrexContext>& f) {
    const Word w = f.word;
    AllegrexContext& ctx = f.ctx;
    const unsigned reg = w.bits & 0x7F;
    const bool control = (w.bits & 0x80) != 0;
    switch (w.rs()) {
    case 0x03:
        if (!control) f.write32(w.rt(), unit::bits(ctx.v[of_single(reg)]));
        else if (reg < unit::kControls) f.write32(w.rt(), ctx.vfpu_control[reg]);
        else return reg == 0x7F;
        return true;
    case 0x07:
        if (!control) ctx.v[of_single(reg)] = unit::number(uint32_t(f.b));
        else unit::write_control(ctx, reg, uint32_t(f.b));                                        // one that does not exist takes nothing
        return true;
    default: return false;
    }
}

// vmfvc, vmtvc: they leave a prefix waiting
bool control_moves(AllegrexContext& ctx, Word w) {
    if (w.bits >> 26 != 0x34) return false;
    const unit::Fields r(w);
    const unsigned which = w.bits >> 16 & 0x3FF;
    if (which == 0x50 && r.n == 3) { ctx.v[of_single(r.d)] = unit::number(unit::read_control(ctx, r.s)); return true; }
    if (which == 0x51 && r.n == 2) { unit::write_control(ctx, r.d, unit::bits(ctx.v[of_single(r.s)])); return true; }
    return false;
}

bool prefixes(AllegrexContext& ctx, Word w) {
    if (w.op() == 0x37) {                                                                         // vpfxs, vpfxt, vpfxd; 6 and 7 are viim and vfim
        const unsigned which = w.bits >> 23 & 7;
        if (which != 0 && which != 2 && which != 4) return false;
        ctx.vfpu_control[which >> 1] = w.bits & (which == 4 ? 0xFFFu : 0xFFFFFu);
        return true;
    }
    if (w.op() != 0x3F) return false;
    if (w.bits == 0xFFFF0000u) return true;                                                       // vnop
    if (w.bits != 0xFFFF0320u && w.bits != 0xFFFF040Du) return false;
    unit::forget_prefix(ctx);                                                                     // vsync, vflush: there is nothing to wait for, but they use up what is waiting
    return true;
}

}  // namespace

bool vector(Frame<AllegrexContext>& f) {
    switch (f.word.op()) {
    case 0x12: return general_moves(f);
    case 0x18: case 0x19: case 0x1B: return vector_lanes(f);
    case 0x34: return control_moves(f.ctx, f.word) || vector_lanes(f);
    case 0x37: return prefixes(f.ctx, f.word) || vector_lanes(f);
    case 0x3C: return vector_matrix(f);
    case 0x3F: return prefixes(f.ctx, f.word);
    default: return false;
    }
}

}  // namespace nue::legacy::mips::interp
