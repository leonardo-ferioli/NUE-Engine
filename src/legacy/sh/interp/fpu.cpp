// Floating point of the SH-4, the 39 rows with kFpu. FPSCR.PR and SZ are asked when the instruction runs; the arithmetic is the host's in the guest's rounding (ops/fpu.hpp), and that is why the module is compiled as generated
// code is (CMakeLists.txt).
#include "interp/processor.hpp"
#include "nue_legacy/sh/ops/vector.hpp"

namespace nue::legacy::sh::interp {
namespace {

bool pairs(const Context& ctx) { return (ctx.fpscr & kFpscrSz) != 0; }
uint32_t width(const Context& ctx) { return pairs(ctx) ? 8 : 4; }

// `fmov` with memory: one register, or a pair by SZ. Bit 0 of the field of a pair chooses the bank.
void load(const Processor& p, uint32_t address, unsigned field) {
    if (!pairs(p.ctx)) { p.ctx.fr[field] = p.load(address, 4); return; }
    const uint64_t both = p.access.load(p.ctx, p.base, address, 8);
    uint32_t* const to = ops::fpu::pair_at(p.ctx, field);
    to[0] = uint32_t(both >> 32);
    to[1] = uint32_t(both);
}
void store(const Processor& p, uint32_t address, unsigned field) {
    if (!pairs(p.ctx)) { p.store(address, p.ctx.fr[field], 4); return; }
    const uint32_t* const from = ops::fpu::pair_at(p.ctx, field);
    p.access.store(p.ctx, p.base, address, uint64_t(from[0]) << 32 | from[1], 8);
}

}  // namespace

bool run_fpu(const Processor& p, const Instruction& i) {
    Context& ctx = p.ctx;
    const unsigned fn = i.n, fm = i.m;
    uint32_t &n = ctx.r[i.n], &m = ctx.r[i.m];
    switch (i.op) {
        // ---- moves
        case Op::fmov_reg: if (pairs(ctx)) ops::fpu::move_pair(ctx, fn, fm); else ctx.fr[fn] = ctx.fr[fm]; break;
        case Op::fmov_load: load(p, m, fn); break;
        case Op::fmov_load_r0: load(p, ctx.r[0] + m, fn); break;
        case Op::fmov_load_inc: load(p, m, fn); m += width(ctx); break;
        case Op::fmov_store: store(p, n, fm); break;
        case Op::fmov_store_r0: store(p, ctx.r[0] + n, fm); break;
        case Op::fmov_store_dec: store(p, n - width(ctx), fm); n -= width(ctx); break;

        // ---- constants, FPUL as a way between the registers, the sign: bits, the same in every mode
        case Op::fldi0: ctx.fr[fn] = 0; break;
        case Op::fldi1: ctx.fr[fn] = 0x3F800000u; break;
        case Op::flds: ctx.fpul = ctx.fr[fm]; break;
        case Op::fsts: ctx.fr[fn] = ctx.fpul; break;
        case Op::fabs: ops::fpu::fabs(ctx, fn); break;
        case Op::fneg: ops::fpu::fneg(ctx, fn); break;

        // ---- arithmetic
        case Op::fadd: ops::fpu::fadd(ctx, fn, fm); break;
        case Op::fsub: ops::fpu::fsub(ctx, fn, fm); break;
        case Op::fmul: ops::fpu::fmul(ctx, fn, fm); break;
        case Op::fdiv: ops::fpu::fdiv(ctx, fn, fm); break;
        case Op::fsqrt: ops::fpu::fsqrt(ctx, fn); break;
        case Op::fmac: ops::fpu::fmac(ctx, fn, fm); break;
        case Op::fcmp_eq: ops::fpu::fcmp_eq(ctx, fn, fm); break;
        case Op::fcmp_gt: ops::fpu::fcmp_gt(ctx, fn, fm); break;

        // ---- conversions. The field of fcnvds and fcnvsd is the number of the pair
        case Op::float_: ops::fpu::float_fpul(ctx, fn); break;
        case Op::ftrc: ops::fpu::ftrc(ctx, fm); break;
        case Op::fcnvds: ops::fpu::fcnvds(ctx, 2 * fm); break;
        case Op::fcnvsd: ops::fpu::fcnvsd(ctx, 2 * fn); break;

        // ---- the four that are not IEEE arithmetic. The fields are numbers of vectors and pairs, the operations take the first register
        case Op::fipr: ops::vector::fipr(ctx, 4 * fn, 4 * fm); break;
        case Op::ftrv: ops::vector::ftrv(ctx, 4 * fn); break;
        case Op::fsca: ops::vector::fsca(ctx, 2 * fn); break;
        case Op::fsrra: ops::vector::fsrra(ctx, fn); break;

        // ---- FPSCR: the other bank and the host's rounding follow it
        case Op::lds_fpscr: ops::status::write_fpscr(ctx, m); break;
        case Op::lds_l_fpscr: { const uint32_t value = p.load(m, 4); m += 4; ops::status::write_fpscr(ctx, value); break; }
        case Op::sts_fpscr: n = ctx.fpscr; break;
        case Op::sts_l_fpscr: p.store(n - 4, ctx.fpscr, 4); n -= 4; break;
        case Op::frchg: ops::status::write_fpscr(ctx, ctx.fpscr ^ kFpscrFr); break;
        case Op::fschg: ctx.fpscr ^= kFpscrSz; break;

        // ---- FPUL
        case Op::lds_fpul: ctx.fpul = m; break;
        case Op::lds_l_fpul: ctx.fpul = p.load(m, 4); m += 4; break;
        case Op::sts_fpul: n = ctx.fpul; break;
        case Op::sts_l_fpul: p.store(n - 4, ctx.fpul, 4); n -= 4; break;
        default: return false;
    }
    return true;
}

}  // namespace nue::legacy::sh::interp
