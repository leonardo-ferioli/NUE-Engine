// The status registers, coprocessors, and the processor's state on the ARM11. All that is the console's to answer goes to A32Host; modes and banks are the run time's (run/a32/modes.cpp).
// An interrupt that may be due after a change of the masks needs nothing here: host->status_changed spends the budget, and the next instruction asks for it.
#pragma once
#include "core.hpp"
#include "nue_legacy/arm/stop.hpp"
#include "nue/core.h"

namespace nue::legacy::arm::interp {

template <int kArch, A32Memory kModel> Go Core<kArch, kModel>::write_status(uint32_t w, uint32_t value) {
    const uint32_t fields = w >> 16 & 15;                       // 1 control, 2 extension, 4 status, 8 flags
    if (w >> 22 & 1) a32_set_saved_status(c, value, fields);
    else a32_set_status(c, value, fields);
    return Go::On;
}
// Bits 27 to 23 are 00010, 20 is 0, and 7 to 4 are 0: mrs, msr from a register.
template <int kArch, A32Memory kModel> Go Core<kArch, kModel>::status(uint32_t w) {
    if (!(w >> 21 & 1)) {
        const uint32_t d = w >> 12 & 15;
        if ((w & 0x000F0FFF) != 0x000F0000 || d == 15) return undefined(w);
        c.r[d] = w >> 22 & 1 ? a32_saved_status(c) : a32_status(c);
        return Go::On;
    }
    const uint32_t m = w & 15;
    if ((w & 0xFFF0) != 0xF000 || (kStrict && (m == 15 || !(w >> 16 & 15)))) return undefined(w);
    return write_status(w, reg(m, 8));
}
// Bits 27 to 23 are 00110 and 20 is 0: msr from a constant. The one that names no field does nothing, and the ARM11 has its hints there.
template <int kArch, A32Memory kModel> Go Core<kArch, kModel>::status_constant(uint32_t w) {
    if (!(w >> 21 & 1) || (w & 0xF000) != 0xF000) return undefined(w);
    if (!(w >> 16 & 15)) {
        if (w >> 22 & 1) return kStrict ? undefined(w) : Go::On;
        const uint32_t hint = w & 0xFFF;
        if (kArch >= 6 && hint >= 1 && hint <= 3) c.budget = 0; // yield, wfe, wfi: the next instruction asks the console, which lets others run. sev, 4, does nothing
        return Go::On;
    }
    return write_status(w, a32_ror(w & 0xFF, w >> 7 & 30));
}

// Bits 27 to 24 are 1110: mrc, mcr and cdp, and on the ARM11 VFP as coprocessors 10 and 11. The system's coprocessor is 15 and the debugger's 14; others are not there, and
// those have no cdp. The ARM7TDMI has none at all.
template <int kArch, A32Memory kModel> Go Core<kArch, kModel>::coprocessor(uint32_t w) {
    const uint32_t cp = w >> 8 & 15;
    if constexpr (kArch >= 6) if (cp == 10 || cp == 11) return w >> 4 & 1 ? vfp_transfer(w) : vfp_data(w);
    if (!kStrict || cp < 14 || !(w >> 4 & 1)) return undefined(w);
    const uint32_t d = w >> 12 & 15, op1 = w >> 21 & 7, n = w >> 16 & 15, m = w & 15, op2 = w >> 5 & 7;
    if (costs_) spend(costs_->coprocessor * costs_->internal);
    if (w >> 20 & 1) {
        if (kArch >= 6 && d != 15 && cp == 15 && op1 == 0 && n == 13 && m == 0 && op2 == 3) { c.r[d] = c.tls; return Go::On; }
        const uint32_t v = c.host->coprocessor_read(c, cp, op1, n, m, op2);
        if (d == 15) a32_set_nzcv(c, v);                        // r15 stands for the four flags
        else c.r[d] = v;
        return Go::On;
    }
    if (d == 15) return undefined(w);
    c.host->coprocessor_write(c, cp, op1, n, m, op2, c.r[d]);
    strangers_ = {};                                            // it may have moved memory
    return Go::On;
}

// ---- the ARM11's own: cps, setend, srs, rfe
template <int kArch, A32Memory kModel> Go Core<kArch, kModel>::state_change(uint32_t clear, uint32_t set) {
    if (clear) a32_change_state(c, clear, set);                 // else it names the A bit alone: aborts that come late, and here none do
    return Go::On;
}
template <int kArch, A32Memory kModel> Go Core<kArch, kModel>::big_endian(uint32_t w) {
    if (first_time("arm_interp setend be", pc_)) nue_log_write(NUE_LOG_ERROR, "arm", nullptr, 0, "%08x: setend be, data in big-endian order: the interpreter does not know that", pc_);
    return stops(A32Stop::Unimplemented, w);
}
// Bits 31 to 28 are 1111, and what is left of that space.
template <int kArch, A32Memory kModel> Go Core<kArch, kModel>::processor(uint32_t w) {
    const auto is_mode = [](uint32_t m) { return m == kModeUser || m == kModeFiq || m == kModeIrq || m == kModeSupervisor || m == kModeAbort || m == kModeUndefined || m == kModeSystem; };
    if (w == 0xF57FF01F) { c.exclusive_bytes = 0; return Go::On; }                                         // clrex
    if ((w & 0xFFF1FE20) == 0xF1000000) {                       // cps, cpsie, cpsid
        const uint32_t change = w >> 18 & 3, mode = w & 31;
        const bool to_mode = w >> 17 & 1, names = w & 0x1C0;    // the bits A, I and F
        if (change == 1 || (!change && !to_mode) || (change != 0) != names || (to_mode ? !is_mode(mode) : mode != 0)) return undefined(w);
        const uint32_t masks = w & (kIrqOff | kFiqOff);         // they are where they are in the status register
        return state_change(masks | (to_mode ? uint32_t(kModeBits) : 0u), (change == 3 ? masks : 0u) | mode);
    }
    if ((w & 0xFFFFFDFF) == 0xF1010000) return w >> 9 & 1 ? big_endian(w) : Go::On;                          // setend; little-endian it is already
    // Two words, r14 or pc at the lower address and the status register behind it, from where the base and the mode of addressing say.
    const bool up = w >> 23 & 1, moves = w >> 21 & 1;
    const int32_t first = up ? (w >> 24 & 1 ? 4 : 0) : w >> 24 & 1 ? -8 : -4;
    if ((w & 0xFE5FFFE0) == 0xF84D0500 && is_mode(w & 31)) {    // srs
        a32_store_return_state<kModel>(c, base, w & 31, first, !moves ? 0 : up ? 8 : -8);
        return Go::On;
    }
    if ((w & 0xFE50FFFF) == 0xF8100A00) {                       // rfe
        const uint32_t n = w >> 16 & 15;
        if (n == 15) return undefined(w);
        const uint32_t a = c.r[n] + uint32_t(first);
        if (moves) c.r[n] += up ? 8 : 0u - 8;                   // of the mode that ends here
        a32_load_return_state<kModel>(c, base, a);
        return Go::Left;
    }
    return undefined(w);
}

}  // namespace nue::legacy::arm::interp
