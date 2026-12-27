// What the instructions of pipeline_cases.hpp do, written a second time and from their descriptions alone: with the status register as one word, wider numbers, and shifts one bit at a time. It shares nothing with the
// emitter or with nue_legacy/sh/ops, so a mistake in either shows as a difference.
#pragma once

#include "pipeline_cases.hpp"

#include <algorithm>
#include <functional>
#include <utility>

namespace nue::legacy::sh::test {

struct Model {
    uint32_t r[16] = {}, bank[8] = {};
    uint32_t pr = 0, gbr = 0, vbr = 0, ssr = 0, spc = 0, sgr = 0, dbr = 0, sr = 0, mach = 0, macl = 0;
    std::function<uint32_t(uint32_t address, unsigned bytes)> read;
    std::function<void(uint32_t address, uint32_t value, unsigned bytes)> write;

    // `pc`: the program counter as an instruction sees it, less 4: its own address, or in a delay slot of the SH-2 the destination - 2. False: not an instruction that is known here.
    bool run(const Case& c, uint32_t pc, Profile p) {
        uint32_t &n = r[c.n], &m = r[c.m], &zero = r[0];
        const uint32_t raw = c.raw, number = uint32_t(int64_t(raw) - (raw & 0x80 ? 256 : 0));
        const uint32_t N = n, M = m;                               // as they were
        const int64_t signed_n = extend(N, 32), signed_m = extend(M, 32);
        switch (c.op) {
            case Op::mov_reg: n = M; break;
            case Op::mov_imm: n = number; break;
            case Op::movt: n = bit(0); break;
            case Op::swap_b: n = M / 65536 * 65536 + M % 256 * 256 + M / 256 % 256; break;
            case Op::swap_w: n = M % 65536 * 65536 + M / 65536; break;
            case Op::xtrct: n = uint32_t((uint64_t(M) << 32 | N) >> 16); break;
            case Op::exts_b: n = uint32_t(extend(M, 8)); break;
            case Op::exts_w: n = uint32_t(extend(M, 16)); break;
            case Op::extu_b: n = M % 256; break;
            case Op::extu_w: n = M % 65536; break;

            case Op::add: n = uint32_t(signed_n + signed_m); break;
            case Op::add_imm: n = uint32_t(signed_n + extend(number, 32)); break;
            case Op::addc: { const uint64_t v = uint64_t(N) + M + bit(0); n = uint32_t(v); set(0, v > 0xFFFFFFFFu); break; }
            case Op::addv: { const int64_t v = signed_n + signed_m; n = uint32_t(v); set(0, v != extend(uint32_t(v), 32)); break; }
            case Op::sub: n = uint32_t(signed_n - signed_m); break;
            case Op::subc: { const int64_t v = int64_t(N) - int64_t(M) - bit(0); n = uint32_t(v); set(0, v < 0); break; }
            case Op::subv: { const int64_t v = signed_n - signed_m; n = uint32_t(v); set(0, v != extend(uint32_t(v), 32)); break; }
            case Op::neg: n = uint32_t(-signed_m); break;
            case Op::negc: { const int64_t v = -int64_t(M) - bit(0); n = uint32_t(v); set(0, v < 0); break; }
            case Op::dt: n = N - 1; set(0, N == 1); break;

            case Op::cmp_eq_imm: set(0, zero == number); break;
            case Op::cmp_eq: set(0, N == M); break;
            case Op::cmp_hs: set(0, !(N < M)); break;
            case Op::cmp_hi: set(0, M < N); break;
            case Op::cmp_ge: set(0, !(signed_n < signed_m)); break;
            case Op::cmp_gt: set(0, signed_m < signed_n); break;
            case Op::cmp_pz: set(0, signed_n > -1); break;
            case Op::cmp_pl: set(0, signed_n > 0); break;
            case Op::cmp_str: { bool same = false; for (unsigned b = 0; b < 32; b += 8) same |= (N >> b) % 256 == (M >> b) % 256; set(0, same); break; }
            case Op::tst: set(0, !(N & M)); break;
            case Op::tst_imm: set(0, !(zero & raw)); break;
            case Op::and_: n = N & M; break;
            case Op::or_: n = N | M; break;
            case Op::xor_: n = (N | M) - (N & M); break;
            case Op::not_: n = 0xFFFFFFFFu - M; break;
            case Op::and_imm: zero &= raw; break;
            case Op::or_imm: zero |= raw; break;
            case Op::xor_imm: zero ^= raw; break;

            case Op::shll: case Op::shal: set(0, N >= 0x80000000u); n = N * 2; break;
            case Op::shlr: set(0, N % 2); n = N / 2; break;
            case Op::shar: set(0, N % 2); n = right(N, 1, N >> 31); break;
            case Op::rotl: set(0, N >= 0x80000000u); n = N * 2 + (N >= 0x80000000u); break;
            case Op::rotr: set(0, N % 2); n = right(N, 1, N % 2); break;
            case Op::rotcl: n = N * 2 + bit(0); set(0, N >= 0x80000000u); break;
            case Op::rotcr: n = right(N, 1, bit(0)); set(0, N % 2); break;
            case Op::shll2: n = N * 4; break;
            case Op::shll8: n = N * 256; break;
            case Op::shll16: n = N * 65536; break;
            case Op::shlr2: n = N / 4; break;
            case Op::shlr8: n = N / 256; break;
            case Op::shlr16: n = N / 65536; break;
            // To the right by 32 less the low five bits, which is 32 when they are 0.
            case Op::shad: n = signed_m >= 0 ? left(N, M % 32) : right(N, 32 - M % 32, N >> 31); break;
            case Op::shld: n = signed_m >= 0 ? left(N, M % 32) : right(N, 32 - M % 32, 0); break;

            case Op::div0u: set(0, false); set(8, false); set(9, false); break;
            case Op::div0s: set(8, signed_n < 0); set(9, signed_m < 0); set(0, (signed_n < 0) != (signed_m < 0)); break;
            case Op::div1: {                                       // on 33 bits: the divisor is taken away when Q is M and added when it is not, and Q says whether the sign that is left is M's
                uint64_t v = uint64_t(N) * 2 + bit(0);
                v = bit(8) == bit(9) ? v - M : v + M;
                n = uint32_t(v);
                set(8, int64_t(v >> 32 & 1) != bit(9));
                set(0, bit(8) == bit(9));
                break;
            }
            case Op::mul_l: macl = uint32_t(uint64_t(N) * M); break;
            case Op::muls_w: macl = uint32_t(extend(N, 16) * extend(M, 16)); break;
            case Op::mulu_w: macl = uint32_t(uint64_t(N % 65536) * (M % 65536)); break;
            case Op::dmuls_l: mac(uint64_t(signed_n * signed_m)); break;
            case Op::dmulu_l: mac(uint64_t(N) * M); break;

            // ---- memory
            case Op::mov_b_load: n = load(M, 1); break;
            case Op::mov_w_load: n = load(M, 2); break;
            case Op::mov_l_load: n = load(M, 4); break;
            case Op::mov_b_store: write(N, M, 1); break;
            case Op::mov_w_store: write(N, M, 2); break;
            case Op::mov_l_store: write(N, M, 4); break;
            case Op::mov_b_load_inc: m = M + 1; n = load(M, 1); break;           // the loaded number wins
            case Op::mov_w_load_inc: m = M + 2; n = load(M, 2); break;
            case Op::mov_l_load_inc: m = M + 4; n = load(M, 4); break;
            case Op::mov_b_store_dec: write(N - 1, M, 1); n = N - 1; break;
            case Op::mov_w_store_dec: write(N - 2, M, 2); n = N - 2; break;
            case Op::mov_l_store_dec: write(N - 4, M, 4); n = N - 4; break;
            case Op::mov_b_load_disp: zero = load(M + raw, 1); break;
            case Op::mov_w_load_disp: zero = load(M + raw * 2, 2); break;
            case Op::mov_l_load_disp: n = load(M + raw * 4, 4); break;
            case Op::mov_b_store_disp: write(N + raw, zero, 1); break;
            case Op::mov_w_store_disp: write(N + raw * 2, zero, 2); break;
            case Op::mov_l_store_disp: write(N + raw * 4, M, 4); break;
            case Op::mov_b_load_r0: n = load(zero + M, 1); break;
            case Op::mov_w_load_r0: n = load(zero + M, 2); break;
            case Op::mov_l_load_r0: n = load(zero + M, 4); break;
            case Op::mov_b_store_r0: write(zero + N, M, 1); break;
            case Op::mov_w_store_r0: write(zero + N, M, 2); break;
            case Op::mov_l_store_r0: write(zero + N, M, 4); break;
            case Op::mov_b_load_gbr: zero = load(gbr + raw, 1); break;
            case Op::mov_w_load_gbr: zero = load(gbr + raw * 2, 2); break;
            case Op::mov_l_load_gbr: zero = load(gbr + raw * 4, 4); break;
            case Op::mov_b_store_gbr: write(gbr + raw, zero, 1); break;
            case Op::mov_w_store_gbr: write(gbr + raw * 2, zero, 2); break;
            case Op::mov_l_store_gbr: write(gbr + raw * 4, zero, 4); break;
            case Op::mov_w_pc: n = load(pc + 4 + raw * 2, 2); break;
            case Op::mov_l_pc: n = load((pc + 4) / 4 * 4 + raw * 4, 4); break;
            case Op::mova: zero = (pc + 4) / 4 * 4 + raw * 4; break;
            case Op::movca_l: write(N, zero, 4); break;
            case Op::and_b_gbr: write(zero + gbr, read(zero + gbr, 1) & raw, 1); break;
            case Op::or_b_gbr: write(zero + gbr, read(zero + gbr, 1) | raw, 1); break;
            case Op::xor_b_gbr: write(zero + gbr, read(zero + gbr, 1) ^ raw, 1); break;
            case Op::tst_b_gbr: set(0, !(read(zero + gbr, 1) & raw)); break;
            case Op::tas_b: { const uint32_t v = read(N, 1); write(N, v | 0x80, 1); set(0, !v); break; }
            case Op::mac_w: {
                const int64_t first = extend(read(n, 2), 16); n += 2;
                const int64_t second = extend(read(m, 2), 16); m += 2;
                if (!bit(1)) { mac((uint64_t(mach) << 32 | macl) + uint64_t(first * second)); break; }
                const int64_t sum = extend(macl, 32) + first * second, kept = std::min<int64_t>(std::max<int64_t>(sum, -0x80000000ll), 0x7FFFFFFFll);
                if (kept != sum) mach |= 1;
                macl = uint32_t(kept);
                break;
            }
            case Op::mac_l: {
                const int64_t first = extend(read(n, 4), 32); n += 4;
                const int64_t second = extend(read(m, 4), 32); m += 4;
                const uint64_t sum = (uint64_t(mach) << 32 | macl) + uint64_t(first * second);
                if (!bit(1)) { mac(sum); break; }
                // The test gives it a sum that is within 48 bits already: with that and a product of 63 the signed number does not overflow.
                mac(uint64_t(std::min<int64_t>(std::max<int64_t>(int64_t(sum), -0x800000000000ll), 0x7FFFFFFFFFFFll)));
                break;
            }

            // ---- control registers
            case Op::ldc_sr: status(M, p); break;
            case Op::ldc_l_sr: { const uint32_t v = read(M, 4); m = M + 4; status(v, p); break; }
            case Op::ldc_gbr: gbr = M; break;
            case Op::ldc_l_gbr: pop(m, gbr); break;
            case Op::ldc_vbr: vbr = M; break;
            case Op::ldc_l_vbr: pop(m, vbr); break;
            case Op::ldc_ssr: ssr = M; break;
            case Op::ldc_l_ssr: pop(m, ssr); break;
            case Op::ldc_spc: spc = M; break;
            case Op::ldc_l_spc: pop(m, spc); break;
            case Op::ldc_dbr: dbr = M; break;
            case Op::ldc_l_dbr: pop(m, dbr); break;
            case Op::ldc_bank: bank[c.n] = M; break;
            case Op::ldc_l_bank: pop(m, bank[c.n]); break;
            case Op::lds_mach: mach = M; break;
            case Op::lds_l_mach: pop(m, mach); break;
            case Op::lds_macl: macl = M; break;
            case Op::lds_l_macl: pop(m, macl); break;
            case Op::lds_pr: pr = M; break;
            case Op::lds_l_pr: pop(m, pr); break;
            case Op::stc_sr: n = sr; break;
            case Op::stc_l_sr: push(n, sr); break;
            case Op::stc_gbr: n = gbr; break;
            case Op::stc_l_gbr: push(n, gbr); break;
            case Op::stc_vbr: n = vbr; break;
            case Op::stc_l_vbr: push(n, vbr); break;
            case Op::stc_sgr: n = sgr; break;
            case Op::stc_l_sgr: push(n, sgr); break;
            case Op::stc_ssr: n = ssr; break;
            case Op::stc_l_ssr: push(n, ssr); break;
            case Op::stc_spc: n = spc; break;
            case Op::stc_l_spc: push(n, spc); break;
            case Op::stc_dbr: n = dbr; break;
            case Op::stc_l_dbr: push(n, dbr); break;
            case Op::stc_bank: n = bank[c.m]; break;
            case Op::stc_l_bank: push(n, bank[c.m]); break;
            case Op::sts_mach: n = mach; break;
            case Op::sts_l_mach: push(n, mach); break;
            case Op::sts_macl: n = macl; break;
            case Op::sts_l_macl: push(n, macl); break;
            case Op::sts_pr: n = pr; break;
            case Op::sts_l_pr: push(n, pr); break;

            case Op::clrt: set(0, false); break;
            case Op::sett: set(0, true); break;
            case Op::clrs: set(1, false); break;
            case Op::sets: set(1, true); break;
            case Op::clrmac: mach = macl = 0; break;
            case Op::nop: case Op::ldtlb: case Op::ocbi: case Op::ocbp: case Op::ocbwb: break;             // they change nothing that the program can see
            default: return false;
        }
        return true;
    }

private:
    static int64_t extend(uint32_t v, unsigned bits) { const int64_t low = int64_t(uint64_t(v) & ((uint64_t(1) << bits) - 1)); return low >= int64_t(1) << (bits - 1) ? low - (int64_t(1) << bits) : low; }
    static uint32_t left(uint32_t v, unsigned by) { while (by--) v = v * 2; return v; }
    static uint32_t right(uint32_t v, unsigned by, uint32_t in) { while (by--) v = v / 2 + in * 0x80000000u; return v; }
    int64_t bit(unsigned n) const { return sr >> n & 1; }
    void set(unsigned n, bool v) { sr = (sr & ~(1u << n)) | uint32_t(v) << n; }
    void mac(uint64_t v) { mach = uint32_t(v >> 32); macl = uint32_t(v); }
    uint32_t load(uint32_t address, unsigned bytes) const { return uint32_t(extend(read(address, bytes), 8 * bytes)); }
    void pop(uint32_t& from, uint32_t& to) { to = read(from, 4); from += 4; }
    void push(uint32_t& on, uint32_t v) { write(on - 4, v, 4); on -= 4; }
    // The bits that the processor has. On the SH-4 bits 30 and 29 together choose the second bank of r0 to r7.
    void status(uint32_t v, Profile p) {
        const uint32_t next = v & (p == Profile::sh4 ? 0x700083F3u : 0x3F3u);
        const bool second = (sr >> 29 & 3) == 3, then_second = (next >> 29 & 3) == 3;
        if (p == Profile::sh4 && second != then_second) for (unsigned i = 0; i < 8; ++i) std::swap(r[i], bank[i]);
        sr = next;
    }
};

}  // namespace nue::legacy::sh::test
