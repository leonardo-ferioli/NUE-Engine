// A second model of the instructions of the FPU that move bits, written for the tests from the processor's description. It shares nothing with ops/fpu.hpp. What computes is not in it: that is compared with exact arithmetic
// (fpu_vectors.py), and the four that are not IEEE with the model of the chip that their operations use, to see that they get the right registers.
#pragma once

#include "fpu_cases.hpp"
#include "fpu_machine.hpp"
#include "nue_legacy/sh/ops/vector.hpp"

#include <algorithm>
#include <array>
#include <iterator>
#include <utility>

namespace nue::legacy::sh::test {

// The part of the processor that these instructions see, the data they may touch, and what the device saw.
struct FpuState {
    static constexpr uint32_t kWords = 128;                      // from kFpuData
    std::array<uint32_t, 16> r{}, fr{}, xf{};
    uint32_t fpscr = 0, fpul = 0, t = 0;
    std::array<uint32_t, kWords> memory{};
    std::vector<FpuAccess> accesses;

    static FpuState of(const FpuMachine& g) {
        FpuState s;
        std::copy(std::begin(g.ctx.r), std::end(g.ctx.r), s.r.begin());
        std::copy(std::begin(g.ctx.fr), std::end(g.ctx.fr), s.fr.begin());
        std::copy(std::begin(g.ctx.xf), std::end(g.ctx.xf), s.xf.begin());
        s.fpscr = g.ctx.fpscr;
        s.fpul = g.ctx.fpul;
        s.t = g.ctx.t;
        for (uint32_t n = 0; n < kWords; ++n) s.memory[n] = g.word(kFpuData + 4 * n);
        s.accesses = g.host.accesses;
        return s;
    }

    // ---- registers and memory
    uint32_t& half(unsigned field, unsigned which) { return (field % 2 ? xf : fr)[field / 2 * 2 + which]; }            // of a pair
    bool plain(uint32_t address) const { return address >= kFpuData && address < kFpuData + 4 * kWords; }
    uint32_t load(uint32_t address) {
        if (plain(address)) return memory[(address - kFpuData) / 4];
        const uint64_t v = fpu_device(address, 4);
        accesses.push_back({address, 4, false, v});
        return uint32_t(v);
    }
    void store(uint32_t address, uint32_t v) {
        if (plain(address)) memory[(address - kFpuData) / 4] = v;
        else accesses.push_back({address, 4, true, v});
    }
    void load_two(uint32_t address, unsigned field) {
        if (plain(address)) { for (unsigned k = 0; k < 2; ++k) half(field, k) = load(address + 4 * k); return; }
        const uint64_t v = fpu_device(address, 8);               // one access. The first register has the high half
        accesses.push_back({address, 8, false, v});
        half(field, 0) = uint32_t(v >> 32);
        half(field, 1) = uint32_t(v & 0xFFFFFFFFu);
    }
    void store_two(uint32_t address, unsigned field) {
        if (plain(address)) { for (unsigned k = 0; k < 2; ++k) store(address + 4 * k, half(field, k)); return; }
        accesses.push_back({address, 8, true, uint64_t(half(field, 0)) * 0x100000000ull + half(field, 1)});
    }
    void set_fpscr(uint32_t v) {
        v %= 0x400000u;
        if ((v / kFpscrFr) % 2 != (fpscr / kFpscrFr) % 2) std::swap(fr, xf);
        fpscr = v;
    }
};

// Runs the instruction of a case; false: it computes, and this does not know what.
inline bool move_by_model(const FpuCase& c, FpuState& s) {
    const bool two = (s.fpscr / kFpscrSz) % 2 != 0, doubles = (s.fpscr / kFpscrPr) % 2 != 0;
    const uint32_t bytes = two ? 8 : 4;
    const auto load = [&](uint32_t address) { if (two) s.load_two(address, c.n); else s.fr[c.n] = s.load(address); };
    const auto store = [&](uint32_t address) { if (two) s.store_two(address, c.m); else s.store(address, s.fr[c.m]); };
    switch (c.op) {
        case Op::fmov_reg:
            if (two) { const uint32_t a = s.half(c.m, 0), b = s.half(c.m, 1); s.half(c.n, 0) = a; s.half(c.n, 1) = b; }
            else s.fr[c.n] = s.fr[c.m];
            return true;
        case Op::fmov_load: load(s.r[c.m]); return true;
        case Op::fmov_load_inc: load(s.r[c.m]); s.r[c.m] += bytes; return true;
        case Op::fmov_load_r0: load(s.r[0] + s.r[c.m]); return true;
        case Op::fmov_store: store(s.r[c.n]); return true;
        case Op::fmov_store_dec: store(s.r[c.n] - bytes); s.r[c.n] -= bytes; return true;
        case Op::fmov_store_r0: store(s.r[0] + s.r[c.n]); return true;
        case Op::fldi0: s.fr[c.n] = 0; return true;
        case Op::fldi1: s.fr[c.n] = 127u * 0x800000u; return true;
        case Op::flds: s.fpul = s.fr[c.m]; return true;
        case Op::fsts: s.fr[c.n] = s.fpul; return true;
        case Op::fabs: s.fr[c.n] %= 0x80000000u; return true;
        case Op::fneg: s.fr[c.n] += 0x80000000u; return true;
        case Op::frchg: s.set_fpscr(s.fpscr ^ kFpscrFr); return true;
        case Op::fschg: s.fpscr ^= kFpscrSz; return true;
        case Op::lds_fpscr: s.set_fpscr(s.r[c.m]); return true;
        case Op::lds_l_fpscr: { const uint32_t v = s.load(s.r[c.m]); s.r[c.m] += 4; s.set_fpscr(v); return true; }
        case Op::sts_fpscr: s.r[c.n] = s.fpscr; return true;
        case Op::sts_l_fpscr: s.store(s.r[c.n] - 4, s.fpscr); s.r[c.n] -= 4; return true;
        case Op::lds_fpul: s.fpul = s.r[c.m]; return true;
        case Op::lds_l_fpul: s.fpul = s.load(s.r[c.m]); s.r[c.m] += 4; return true;
        case Op::sts_fpul: s.r[c.n] = s.fpul; return true;
        case Op::sts_l_fpul: s.store(s.r[c.n] - 4, s.fpul); s.r[c.n] -= 4; return true;

        case Op::fipr: if (!doubles) s.fr[4 * c.n + 3] = ops::vector::inner_product(&s.fr[4 * c.m], &s.fr[4 * c.n], s.fpscr); return true;
        case Op::ftrv: if (!doubles) ops::vector::transform(s.xf.data(), &s.fr[4 * c.n], s.fpscr); return true;
        case Op::fsrra: if (!doubles) s.fr[c.n] = ops::vector::inverse_root(s.fr[c.n], s.fpscr); return true;
        case Op::fsca:
            if (!doubles) { const uint32_t* const sine = ops::vector::sines(s.fpscr); s.fr[2 * c.n] = sine[s.fpul % 65536]; s.fr[2 * c.n + 1] = sine[(s.fpul + 16384) % 65536]; }
            return true;
        default: return false;
    }
}

}  // namespace nue::legacy::sh::test
