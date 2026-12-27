// Scalar floating point: rounding to single, conversions to and from integers, moves, fsel, FPSCR. Owner: package ppc-float. Ported from the printers of
// src/legacy/x360/recomp/recompiler.cpp (docs/THIRD_PARTY_PPC.md).
//
// Of FPSCR the rounding mode is real, and so is NI on the 750 family; the other bits are kept as the guest writes them, with FEX and VX following from the rest, and no
// operation sets one. So CR1 of a record form shows what was written, never that an operation was inexact or invalid.
#include "recomp/float_mode.hpp"

namespace nue::legacy::ppc::tool {
namespace {

// The bits of the source with another sign. Written as integers: a NaN has a sign as well, and it changes.
void move(Emitter& e, const char* sign) {
    const uint32_t from = e.i.rb(), to = e.i.rd();
    if (*sign) e.line("{}.u64 = {}.u64 {};", e.f(to), e.f(from), sign);
    else if (to != from) e.line("{}.f64 = {}.f64;", e.f(to), e.f(from));
}

// The word, or the doubleword, that the double is. In the present rounding mode, or cut. The 750 family says what is above the word; the Cell extends the sign.
void to_integer(Emitter& e, bool doubleword, bool cut) {
    std::string b = e.f(e.i.rb()) + ".f64";
    if (!cut) {
        scalar_mode(e);                                                 // a denormal number rounds up to 1 in one of the modes; cut it is 0 anyway
        b = fmt::format("ppc_round({})", b);
    }
    if (doubleword) e.line("{}.s64 = ppc_to_doubleword({});", e.f(e.i.rd()), b);
    else if (e.cpu.paired) e.line("{}.u64 = ppc_word_750({});", e.f(e.i.rd()), b);
    else e.line("{}.s64 = ppc_to_word({});", e.f(e.i.rd()), b);
}

// FM has a bit for each field of four, the first field first.
uint32_t fields(uint32_t fm) {
    uint32_t mask = 0;
    for (uint32_t n = 0; n < 8; ++n) if (fm & (0x80u >> n)) mask |= 0xF0000000u >> (4 * n);
    return mask;
}

bool emit_status(Emitter& e) {
    const Insn& i = e.i;
    switch (i.op) {
        case Op::mffs:                                                  // above the word: measured on the 750 family, open in the architecture
            e.line("{}.u64 = {}ppc_read_fpscr(ctx);", e.f(i.rd()), e.cpu.paired ? "0xFFF8000000000000ull | " : "");
            break;
        case Op::mtfsf: e.line("ppc_write_fpscr(ctx, {}.u32, 0x{:X}u);", e.f(i.rb()), fields(i.bits(7, 15))); break;
        case Op::mtfsfi: e.line("ppc_write_fpscr(ctx, 0x{:X}u, 0x{:X}u);", i.bits(16, 20) << (28 - 4 * i.crfd()), 0xFu << (28 - 4 * i.crfd())); break;
        case Op::mtfsb0: e.line("ppc_write_fpscr(ctx, 0, 0x{:X}u);", 0x80000000u >> i.rd()); break;
        case Op::mtfsb1: e.line("ppc_set_fpscr_bit(ctx, 0x{:X}u);", 0x80000000u >> i.rd()); break;
        case Op::mcrfs: e.line("{}.set(ppc_take_fpscr_field(ctx, {}));", e.cr(i.crfd()), i.crfs()); return true;
        default: return false;
    }
    float_record(e);
    return true;
}
}  // namespace

bool emit_float_convert(Emitter& e) {
    const Insn& i = e.i;
    switch (i.op) {
        case Op::frsp:
            scalar_mode(e);
            float_result(e, fmt::format("{}{}.f64)", e.options.exact_single ? "ppc_exact_frsp(ctx, " : "ppc_single(", e.f(i.rb())), true);
            break;
        case Op::fctiw: to_integer(e, false, false); break;
        case Op::fctiwz: to_integer(e, false, true); break;
        case Op::fctid: to_integer(e, true, false); break;
        case Op::fctidz: to_integer(e, true, true); break;
        case Op::fcfid: e.line("{}.f64 = double({}.s64);", e.f(i.rd()), e.f(i.rb())); break;
        case Op::fmr: move(e, ""); break;
        case Op::fneg: move(e, "^ 0x8000000000000000ull"); break;
        case Op::fabs: move(e, "& 0x7FFFFFFFFFFFFFFFull"); break;
        case Op::fnabs: move(e, "| 0x8000000000000000ull"); break;
        case Op::fsel:                                                  // -0 counts as 0, a NaN as less
            scalar_mode(e);
            e.line("{}.f64 = {}.f64 >= 0.0 ? {}.f64 : {}.f64;", e.f(i.rd()), e.f(i.ra()), e.f(i.rc()), e.f(i.rb()));
            break;
        default: return emit_status(e);
    }
    float_record(e);
    return true;
}

}  // namespace nue::legacy::ppc::tool
