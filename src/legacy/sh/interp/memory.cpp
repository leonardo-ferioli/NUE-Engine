// Loads and stores of the general registers, literals, `mova`, the forms with GBR, `tas.b`, the two products that read their operands from memory, `movca.l`, `pref`, cache instructions. Which register moves when is what
// goes wrong here: `mov.l Rm,@-Rn` stores the old Rm, `mov.l @Rm+,Rn` keeps what was loaded, and `mac` reads the operand at Rn first and moves a register twice that it is given twice.
#include "interp/processor.hpp"
#include "nue_legacy/sh/ops/integer.hpp"

namespace nue::legacy::sh::interp {

bool run_memory(const Processor& p, const Instruction& i, uint32_t pc) {
    Context& ctx = p.ctx;
    uint32_t &n = ctx.r[i.n], &m = ctx.r[i.m], &r0 = ctx.r[0];
    const uint32_t by = i.displacement();
    // There is no load without a sign.
    const auto byte = [&](uint32_t address) { return uint32_t(int32_t(int8_t(p.load(address, 1)))); };
    const auto half = [&](uint32_t address) { return uint32_t(int32_t(int16_t(p.load(address, 2)))); };
    const auto word = [&](uint32_t address) { return p.load(address, 4); };
    const uint32_t gbr = ctx.gbr;
    switch (i.op) {
        case Op::mov_b_load: n = byte(m); break;
        case Op::mov_w_load: n = half(m); break;
        case Op::mov_l_load: n = word(m); break;
        case Op::mov_b_store: p.store(n, m, 1); break;
        case Op::mov_w_store: p.store(n, m, 2); break;
        case Op::mov_l_store: p.store(n, m, 4); break;

        case Op::mov_b_load_inc: { const uint32_t v = byte(m); m += 1; n = v; break; }
        case Op::mov_w_load_inc: { const uint32_t v = half(m); m += 2; n = v; break; }
        case Op::mov_l_load_inc: { const uint32_t v = word(m); m += 4; n = v; break; }
        case Op::mov_b_store_dec: p.store(n - 1, m, 1); n -= 1; break;
        case Op::mov_w_store_dec: p.store(n - 2, m, 2); n -= 2; break;
        case Op::mov_l_store_dec: p.store(n - 4, m, 4); n -= 4; break;

        case Op::mov_b_load_disp: r0 = byte(m + by); break;
        case Op::mov_w_load_disp: r0 = half(m + by); break;
        case Op::mov_l_load_disp: n = word(m + by); break;
        case Op::mov_b_store_disp: p.store(n + by, r0, 1); break;
        case Op::mov_w_store_disp: p.store(n + by, r0, 2); break;
        case Op::mov_l_store_disp: p.store(n + by, m, 4); break;

        case Op::mov_b_load_r0: n = byte(r0 + m); break;
        case Op::mov_w_load_r0: n = half(r0 + m); break;
        case Op::mov_l_load_r0: n = word(r0 + m); break;
        case Op::mov_b_store_r0: p.store(r0 + n, m, 1); break;
        case Op::mov_w_store_r0: p.store(r0 + n, m, 2); break;
        case Op::mov_l_store_r0: p.store(r0 + n, m, 4); break;

        case Op::mov_b_load_gbr: r0 = byte(gbr + by); break;
        case Op::mov_w_load_gbr: r0 = half(gbr + by); break;
        case Op::mov_l_load_gbr: r0 = word(gbr + by); break;
        case Op::mov_b_store_gbr: p.store(gbr + by, r0, 1); break;
        case Op::mov_w_store_gbr: p.store(gbr + by, r0, 2); break;
        case Op::mov_l_store_gbr: p.store(gbr + by, r0, 4); break;

        // ---- from the program counter
        case Op::mov_w_pc: n = half(i.target_from(pc)); break;
        case Op::mov_l_pc: n = word(i.target_from(pc)); break;
        case Op::mova: r0 = i.target_from(pc); break;

        // ---- one byte, read and written
        case Op::and_b_gbr: { const uint32_t at = r0 + gbr; p.store(at, p.load(at, 1) & i.uimm(), 1); break; }
        case Op::or_b_gbr: { const uint32_t at = r0 + gbr; p.store(at, p.load(at, 1) | i.uimm(), 1); break; }
        case Op::xor_b_gbr: { const uint32_t at = r0 + gbr; p.store(at, p.load(at, 1) ^ i.uimm(), 1); break; }
        case Op::tst_b_gbr: ctx.t = (p.load(r0 + gbr, 1) & i.uimm()) == 0; break;
        case Op::tas_b: { const uint32_t at = n, before = p.load(at, 1); p.store(at, before | 0x80, 1); ctx.t = before == 0; break; }

        // ---- products of numbers in memory
        case Op::mac_w: {
            const uint32_t first = p.load(n, 2);
            n += 2;
            const uint32_t second = p.load(m, 2);
            m += 2;
            ops::integer::mac_w(ctx, uint16_t(first), uint16_t(second));
            break;
        }
        case Op::mac_l: {
            const uint32_t first = p.load(n, 4);
            n += 4;
            const uint32_t second = p.load(m, 4);
            m += 4;
            ops::integer::mac_l(ctx, first, second);
            break;
        }

        // ---- the cache. movca.l takes the line without reading it from memory, which nobody can tell from a store
        case Op::movca_l: p.store(n, r0, 4); break;
        case Op::ocbi: p.outside([&](Host& host) { host.cache(ctx, n, CacheOp::invalidate); }); break;
        case Op::ocbp: p.outside([&](Host& host) { host.cache(ctx, n, CacheOp::purge); }); break;
        case Op::ocbwb: p.outside([&](Host& host) { host.cache(ctx, n, CacheOp::write_back); }); break;
        // Sends a store queue when the address is in theirs; anywhere else it is a hint.
        case Op::pref: if ((n & 0xFC000000u) == 0xE0000000u) p.outside([&](Host& host) { host.prefetch(ctx, p.base, n); }); break;
        default: return false;
    }
    return true;
}

}  // namespace nue::legacy::sh::interp
