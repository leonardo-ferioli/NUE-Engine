// Processor modes and their registers. After ndskit's runtime/core.cpp (MIT, docs/THIRD_PARTY_ARM.md).
#include "nue_legacy/arm/a32/run.hpp"

#include <utility>

namespace nue::legacy::arm {
namespace {
uint32_t bank_of(uint32_t mode) {
    switch (mode & kModeBits) {
        case kModeFiq: return kBankFiq;
        case kModeIrq: return kBankIrq;
        case kModeSupervisor: return kBankSupervisor;
        case kModeAbort: return kBankAbort;
        case kModeUndefined: return kBankUndefined;
        default: return kBankUser;
    }
}
void set_mode(A32Context& c, uint32_t mode) {
    const uint32_t from = bank_of(c.mode), to = bank_of(mode);
    if (from != to) {
        c.bank_r13_r14[from][0] = c.r[13];
        c.bank_r13_r14[from][1] = c.r[14];
        if ((from == kBankFiq) != (to == kBankFiq)) for (uint32_t i = 0; i < 5; ++i) std::swap(c.r[8 + i], c.fiq_r8_r12[i]);
        c.r[13] = c.bank_r13_r14[to][0];
        c.r[14] = c.bank_r13_r14[to][1];
    }
    c.mode = mode;
}
}  // namespace

uint32_t a32_status(const A32Context& c, bool thumb) {
    return c.n << 31 | c.z << 30 | c.c << 29 | c.v << 28 | c.q << 27 | c.ge << 16 | uint32_t(thumb) << 5 | c.mode;
}
void a32_set_status(A32Context& c, uint32_t value, uint32_t fields) {
    if (fields & 8) {
        c.n = value >> 31;
        c.z = value >> 30 & 1;
        c.c = value >> 29 & 1;
        c.v = value >> 28 & 1;
        c.q = value >> 27 & 1;
    }
    if (fields & 4) c.ge = value >> 16 & 15;
    if (fields & 1 && (c.mode & kModeBits) != kModeUser) {
        set_mode(c, (value & (kModeBits | kFiqOff | kIrqOff)) | 0x10);
        if (c.host->status_changed) c.host->status_changed(c);
    }
}
uint32_t a32_saved_status(const A32Context& c) {
    const uint32_t bank = bank_of(c.mode);
    return bank == kBankUser ? a32_status(c) : c.bank_spsr[bank];
}
void a32_set_saved_status(A32Context& c, uint32_t value, uint32_t fields) {
    const uint32_t bank = bank_of(c.mode);
    if (bank == kBankUser) return;
    uint32_t mask = 0;
    for (uint32_t i = 0; i < 4; ++i) if (fields >> i & 1) mask |= 0xFFu << (8 * i);
    c.bank_spsr[bank] = (c.bank_spsr[bank] & ~mask) | (value & mask);
}
uint32_t a32_user_register(const A32Context& c, uint32_t n) {
    const uint32_t bank = bank_of(c.mode);
    if (n >= 13 && n < 15 && bank != kBankUser) return c.bank_r13_r14[kBankUser][n - 13];
    if (n >= 8 && n < 13 && bank == kBankFiq) return c.fiq_r8_r12[n - 8];
    return c.r[n];
}
void a32_set_user_register(A32Context& c, uint32_t n, uint32_t value) {
    const uint32_t bank = bank_of(c.mode);
    if (n >= 13 && n < 15 && bank != kBankUser) c.bank_r13_r14[kBankUser][n - 13] = value;
    else if (n >= 8 && n < 13 && bank == kBankFiq) c.fiq_r8_r12[n - 8] = value;
    else c.r[n] = value;
}
void a32_exception_return(A32Context& c, uint8_t* base, uint32_t target) {
    bool thumb = false;
    if (bank_of(c.mode) != kBankUser) {
        const uint32_t saved = c.bank_spsr[bank_of(c.mode)];
        thumb = saved >> 5 & 1;
        a32_set_status(c, saved, 15);
    }
    c.r[15] = thumb ? target | 1 : target & ~3u;
    if (c.host->exception_return) c.host->exception_return(c, base);
}
void a32_enter_exception(A32Context& c, uint32_t mode, uint32_t link, bool thumb) {
    const uint32_t status = a32_status(c, thumb);
    set_mode(c, mode | kIrqOff | (c.mode & kFiqOff) | (mode == kModeFiq ? uint32_t(kFiqOff) : 0u));
    c.bank_spsr[bank_of(mode)] = status;
    c.r[14] = link;
}

}  // namespace nue::legacy::arm
