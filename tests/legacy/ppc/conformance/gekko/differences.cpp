#include "conformance/gekko/differences.hpp"

#include "conformance/gekko/words.hpp"
#include "paired/model.hpp"
#include "quantized/model.hpp"

namespace nue::legacy::ppc::test {
namespace {
using tool::Op;

// ---- what the instructions do. The floating-point arithmetic is that of the scalar and paired tests, on integers.
bool by_the_model(const Seen& s, Definition& d) {
    Floats f;
    for (uint32_t n = 0; n < 32; ++n) for (uint32_t h = 0; h < 2; ++h) f.f[n][h] = s.before.f[n][h];
    f.cr = s.before.cr;
    f.fpscr = s.before.fpscr;
    if (tool::info(s.i.op).ext == tool::Ext::Paired) {
        PairModel m(f, s.exact);
        if (!m.run(s.i)) return false;
        d.match[0] = m.match[0];
        d.match[1] = m.match[1];
    } else {
        FloatModel m(f, false, s.exact);
        if (!m.run(s.i)) return false;
        d.match[0] = d.match[1] = m.match;
    }
    d.after = s.before;
    for (uint32_t n = 0; n < 32; ++n) for (uint32_t h = 0; h < 2; ++h) d.after.f[n][h] = f.f[n][h];
    d.after.cr = f.cr;
    d.after.fpscr = f.fpscr;
    return true;
}

uint32_t read(const uint8_t* memory, uint32_t address, uint32_t bytes) {
    uint32_t v = 0;
    for (uint32_t k = 0; k < bytes; ++k) v = v << 8 | memory[address + k];
    return v;
}
void write(uint8_t* memory, uint32_t address, uint32_t bytes, uint32_t v) { for (uint32_t k = 0; k < bytes; ++k) memory[address + k] = uint8_t(v >> (8 * (bytes - 1 - k))); }

void update(const Seen& s, Definition& d) {
    d.after = s.before;
    if (with_update(s.i.op)) d.after.r[s.i.ra()] = s.ea;
}
bool load_single(const Seen& s, Definition& d) {
    update(s, d);
    d.after.f[s.i.rd()][0] = d.after.f[s.i.rd()][1] = widened(read(d.memory, s.ea, 4));
    return true;
}
// Of a number that no single holds, the bits are cut (Book I, "Floating-Point Store Instructions"); below 2^-149 the architecture leaves the word open, and here it is
// what the first line gives.
bool store_single(const Seen& s, Definition& d) {
    update(s, d);
    const uint64_t v = s.before.f[s.i.rd()][0];
    const uint32_t e = uint32_t(v >> 52) & 0x7FF;
    uint32_t w = (uint32_t(v >> 32) & 0xC0000000u) | (uint32_t(v >> 29) & 0x3FFFFFFFu);
    if (e >= 874 && e <= 896) w = (uint32_t(v >> 32) & 0x80000000u) | uint32_t(((v & kFraction) | 1ull << 52) >> (926 - e));
    write(d.memory, s.ea, 4, w);
    return true;
}
bool quantized(const Seen& s, Definition& d) {
    update(s, d);
    const bool indexed = s.i.op == Op::psq_lx || s.i.op == Op::psq_lux || s.i.op == Op::psq_stx || s.i.op == Op::psq_stux;
    const uint32_t gqr = s.before.gqr[uint32_t(s.i.operand(indexed ? tool::Field::ps_IX : tool::Field::ps_I))];
    const bool one = s.i.operand(indexed ? tool::Field::ps_WX : tool::Field::ps_W) != 0;
    const bool store = s.i.op == Op::psq_st || s.i.op == Op::psq_stu || s.i.op == Op::psq_stx || s.i.op == Op::psq_stux;
    const uint32_t type = (store ? gqr : gqr >> 16) & 7, scale = (store ? gqr >> 8 : gqr >> 24) & 63, bytes = value_bytes(type);
    for (uint32_t h = 0; h < (one ? 1u : 2u); ++h) {
        if (store) write(d.memory, s.ea + h * bytes, bytes, model_store(type, scale, s.before.f[s.i.rd()][h]));
        else d.after.f[s.i.rd()][h] = model_load(type, scale, read(d.memory, s.ea + h * bytes, bytes));
    }
    if (!store && one) d.after.f[s.i.rd()][1] = 0x3FF0000000000000ull;
    return true;
}

// ---- which instruction
bool is_fused(const Seen& s) {
    switch (s.i.op) {
        case Op::fmadd: case Op::fmadds: case Op::fmsub: case Op::fmsubs: case Op::fnmadd: case Op::fnmadds: case Op::fnmsub: case Op::fnmsubs: return true;
        default: return false;
    }
}
bool is_estimate(const Seen& s) { return s.i.op == Op::fres || s.i.op == Op::frsqrte || s.i.op == Op::ps_res || s.i.op == Op::ps_rsqrte; }
bool is_compare(const Seen& s) { return s.i.op == Op::fcmpu || s.i.op == Op::fcmpo; }
bool is_conversion(const Seen& s) { return s.i.op == Op::fctiw || s.i.op == Op::fctiwz; }
bool is_status(const Seen& s) {
    switch (s.i.op) {
        case Op::mffs: case Op::mcrfs: case Op::mtfsf: case Op::mtfsfi: case Op::mtfsb0: case Op::mtfsb1: return true;
        default: return false;
    }
}
bool is_paired_arithmetic(const Seen& s) {
    switch (s.i.op) {
        case Op::ps_add: case Op::ps_sub: case Op::ps_mul: case Op::ps_div: case Op::ps_muls0: case Op::ps_muls1: case Op::ps_madd: case Op::ps_msub: case Op::ps_nmadd:
        case Op::ps_nmsub: case Op::ps_madds0: case Op::ps_madds1: case Op::ps_sum0: case Op::ps_sum1: return true;
        default: return false;
    }
}
bool is_double(const Seen& s) { return s.i.op == Op::fadd || s.i.op == Op::fsub || s.i.op == Op::fmul || s.i.op == Op::fdiv; }
bool is_single_result(const Seen& s) { return s.i.op == Op::fadds || s.i.op == Op::fsubs || s.i.op == Op::fmuls || s.i.op == Op::fdivs || s.i.op == Op::frsp; }
bool is_load_single(const Seen& s) { return s.i.op == Op::lfs || s.i.op == Op::lfsu || s.i.op == Op::lfsx || s.i.op == Op::lfsux; }
bool is_store_single(const Seen& s) { return s.i.op == Op::stfs || s.i.op == Op::stfsu || s.i.op == Op::stfsx || s.i.op == Op::stfsux; }
bool is_quantized_access(const Seen& s) { return is_quantized(s.i.op); }

uint32_t a(const Seen& s) { return s.before.r[s.i.ra()]; }
uint32_t b(const Seen& s) { return s.before.r[s.i.rb()]; }

Difference g_accepted[] = {
    {"divw, divwu without a result", "pureikyubu leaves the register and CR0 alone. The 750 family gives -1 for a negative dividend and 0 for any other (measured: Dolphin, decaf-emu)", false,
        [](const Seen& s) { return (s.i.op == Op::divw || s.i.op == Op::divwu) && (b(s) == 0 || (s.i.op == Op::divw && a(s) == 0x80000000u && b(s) == 0xFFFFFFFFu)); },
        [](const Seen& s, Definition& d) {
            d.after = s.before;
            const uint32_t v = s.i.op == Op::divw && a(s) >> 31 ? 0xFFFFFFFFu : 0;
            d.after.r[s.i.rd()] = v;
            if (s.i.record()) d.after.cr = (s.before.cr & 0x0FFFFFFFu) | (v ? 0x80000000u : 0x20000000u) | (s.before.xer >> 31) << 28;
            return true;
        }, 0},
    {"sraw at the ends", "the amount is the last 6 bits of rB. When they are 0 nothing is shifted out and CA is 0: pureikyubu looks at the whole register. From 32 on every bit is, and CA is "
        "the sign: pureikyubu leaves the sign itself out, which shows for 0x80000000", false,
        [](const Seen& s) { return s.i.op == Op::sraw && ((b(s) != 0 && (b(s) & 63) == 0) || ((b(s) & 32) && s.before.r[s.i.rd()] == 0x80000000u)); },
        [](const Seen& s, Definition& d) { d.after.xer = (s.reference.xer & ~0x20000000u) | (b(s) & 32 ? 0x20000000u : 0); return true; }, 0},
    {"crorc", "one bit is written. pureikyubu writes 1 into every bit before it as well when the second operand is 0", false,
        [](const Seen& s) { return s.i.op == Op::crorc; },
        [](const Seen& s, Definition& d) {
            const uint32_t cr = s.before.cr, bit = 0x80000000u >> s.i.rd();
            d.after.cr = (cr & ~bit) | (cr << s.i.ra() >> 31 || !(cr << s.i.rb() >> 31) ? bit : 0);
            return true;
        }, 0},
    {"mtspr to XER", "pureikyubu keeps bits that are reserved. Here XER is SO, OV, CA and the byte count", false,
        [](const Seen& s) { return s.i.op == Op::mtspr && s.i.spr() == 1; },
        [](const Seen& s, Definition& d) { d.after.xer = s.reference.xer & 0xE000007Fu; return true; }, 0},
    {"lswx of 0 bytes", "the architecture leaves rD open; it stays as it was, and pureikyubu clears it", false,
        [](const Seen& s) { return s.i.op == Op::lswx && (s.before.xer & 0x7F) == 0; },
        [](const Seen& s, Definition& d) { d.after = s.before; return true; }, 0},
    {"bcl, bclrl, bcctrl that are not taken", "LR gets the next address whether the branch is taken or not (Book I, 2.4.1). pureikyubu writes it only when it is", false,
        [](const Seen& s) { return is_branch(s.i.op) && s.i.link() && s.next == s.i.address + 4; },
        [](const Seen& s, Definition& d) { d.after.lr = s.i.address + 4; return true; }, 0},

    {"fcmpu, fcmpo", "pureikyubu writes the result into FPSCR too, and VXSNAN. No operation sets a status bit here (float/README.md, 5)", false, is_compare, by_the_model, 0},
    {"mffs, mcrfs, mtfsf, mtfsfi, mtfsb0, mtfsb1", "pureikyubu shifts the fields to wrong places (mtfsf one field too far, mcrfs and mtfsfi by the field's number and not four times "
        "that), keeps the exceptions that mcrfs clears, takes FEX and VX as they are written, and leaves 0 above FPSCR", false, is_status, by_the_model, 0},
    {"fmadd, fmsub, fnmadd, fnmsub and their single forms", "one operation, rounded once (Book I, 4.6.5.2). pureikyubu rounds the product first", false, is_fused, by_the_model, 0},
    {"fres, frsqrte, ps_res, ps_rsqrte", "the estimates of the processor, from its tables. pureikyubu divides", false, is_estimate, by_the_model, 0},
    {"fctiw, fctiwz", "fctiw rounds as FPSCR says and pureikyubu cuts; what does not fit is the nearest integer that does; above the word is what the 750 family leaves there and "
        "not 0", false, is_conversion, by_the_model, 0},
    {"ps_add, ps_mul, ps_madd and the rest of the paired arithmetic", "the results are singles, and a sum of a product is rounded once. pureikyubu leaves doubles in both halves", false,
        is_paired_arithmetic, by_the_model, 0},
    {"fadd, fsub, fmul, fdiv", "the NaN of an invalid operation is positive, and of two NaNs the first counts. pureikyubu gives what the host does", true, is_double, by_the_model, 0},
    {"fadds, fsubs, fmuls, fdivs, frsp", "the same; and one rounding also for operands that are no singles, and 25 bits of the second factor of fmuls", true, is_single_result, by_the_model, 0},
    {"lfs and its forms", "a load moves bits: a signalling NaN stays one. pureikyubu converts, which makes it quiet", false, is_load_single, load_single, 0},
    {"stfs and its forms", "a store cuts what the single has no place for. pureikyubu rounds, and makes a signalling NaN quiet", false, is_store_single, store_single, 0},
    {"psq_l, psq_st and their forms", "as measured on a Wii U (ppc750cl.s): a NaN is stored as the limit on the side of its sign, a denormal number as 0 with its sign, and a load of floats "
        "moves bits. pureikyubu stores every NaN as the highest number and a denormal one as +0", false, is_quantized_access, quantized, 0},
};
}  // namespace

std::span<Difference> accepted_differences() { return g_accepted; }

}  // namespace nue::legacy::ppc::test
