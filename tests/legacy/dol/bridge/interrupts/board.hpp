// Everything that can interrupt: the status registers of the devices, and the SDK's number for each of their bits.
#pragma once
#include "machine/fakes.hpp"

#include <functional>

namespace nue::legacy::dol::test {

inline constexpr uint32_t kHandlers = 0x80003040, kExceptions = 0x80003000, kContextPointer = 0x800000D4, kContext = 0x80010000, kOtherContext = 0x80011000;
inline constexpr uint32_t kHandlerCode = 0x80004000;

struct Source { uint32_t number; Interrupt line; uint32_t status, bit; };       // `status`: a physical address, 0 when the line itself says it all
inline const std::vector<Source>& sources() {
    static const std::vector<Source> all = {
        {0, Interrupt::Memory, 0x0C00401E, 1}, {1, Interrupt::Memory, 0x0C00401E, 2}, {2, Interrupt::Memory, 0x0C00401E, 4}, {3, Interrupt::Memory, 0x0C00401E, 8},
        {4, Interrupt::Memory, 0x0C00401E, 16}, {5, Interrupt::Dsp, 0x0C00500A, 8}, {6, Interrupt::Dsp, 0x0C00500A, 0x20}, {7, Interrupt::Dsp, 0x0C00500A, 0x80},
        {8, Interrupt::Streaming, 0x0C006C00, 8}, {9, Interrupt::Expansion, 0x0C006800, 2}, {10, Interrupt::Expansion, 0x0C006800, 8},
        {11, Interrupt::Expansion, 0x0C006800, 0x800}, {12, Interrupt::Expansion, 0x0C006814, 2}, {13, Interrupt::Expansion, 0x0C006814, 8},
        {14, Interrupt::Expansion, 0x0C006814, 0x800}, {15, Interrupt::Expansion, 0x0C006828, 2}, {16, Interrupt::Expansion, 0x0C006828, 8},
        {17, Interrupt::Command, 0, 0}, {18, Interrupt::Token, 0, 0}, {19, Interrupt::Finish, 0, 0}, {20, Interrupt::Serial, 0, 0}, {21, Interrupt::Disc, 0, 0},
        {22, Interrupt::Reset, 0, 0}, {23, Interrupt::Error, 0, 0}, {24, Interrupt::Video, 0, 0}, {25, Interrupt::Debug, 0, 0}, {26, Interrupt::HighSpeed, 0, 0},
        {27, Interrupt::Hollywood, 0, 0}};
    return all;
}

// A guest whose handlers are one host function: it notes what it was called with, acknowledges, and leaves every register different.
struct Board {
    struct Served { uint32_t number, context, msr; };
    std::unique_ptr<Guest> guest;
    FakeDevice registers;                                       // all of 0x0C000000, or 0x0D000000 on the Wii
    std::vector<Served> served;
    std::function<void(Board&, ppc::PPCContext750&)> during;    // what else the handler does
    static inline Board* current = nullptr;
    bool wii;

    explicit Board(bool wii_ = false, uint32_t loop_budget = 64) : guest(make_guest(wii_, false, loop_budget)), wii(wii_) {
        current = this;
        guest->bus().attach(0x0C000000, 0x8000, registers);
        if (wii) guest->bus().attach(0x0D000000, 0x8000, registers);
        guest->replace(kHandlerCode, &handler);
        for (uint32_t n = 0; n < 28; ++n) put(*guest, kHandlers + 4 * n, kHandlerCode);
        guest->set_interrupt_mask(0x7FFF);
        put(*guest, kContextPointer, kContext);
    }
    uint32_t& status(const Source& s) { return registers.values[s.status & 0xFFFF]; }
    void raise(uint32_t number) {
        const Source& s = sources()[number];
        if (s.status) status(s) |= s.bit;
        guest->interrupts().set(s.line, true);
    }
    void acknowledge(uint32_t number) {
        const Source& s = sources()[number];
        if (s.status) status(s) &= ~s.bit;
        bool more = false;                                      // the line stays up while any other reason of it does
        for (const Source& o : sources()) if (o.line == s.line && o.status) more = more || (status(o) & o.bit);
        if (!more) guest->interrupts().set(s.line, false);
    }
    std::vector<uint32_t> numbers() const {
        std::vector<uint32_t> all;
        for (const Served& s : served) all.push_back(s.number);
        return all;
    }
    static void handler(ppc::PPCContext750& ctx, uint8_t*) {
        Board& b = *current;
        const uint32_t number = ctx.r3.u32;
        b.served.push_back({number, ctx.r4.u32, ctx.msr});
        b.acknowledge(number);                                  // for the decrementer, exception 8, this touches a line that is down
        if (b.during) b.during(b, ctx);
        spoil(ctx);
    }
    static void spoil(ppc::PPCContext750& ctx) {
        for (int r = 0; r < 32; ++r) if (r != 1 && r != 2 && r != 13) ctx.r[r].u64 = 0xDEAD0000u + uint32_t(r);
        for (int f = 0; f < 32; ++f) ctx.f[f].f64 = ctx.f[f].ps1 = -1;
        for (int q = 0; q < 8; ++q) ctx.gqr[q] = 0xDEADu;
        ctx.lr = ctx.ctr.u64 = 0xDEAD;
        ctx.xer.set(0xE000007F);
        ctx.cr0.set(15);
        ctx.cr7.set(15);
    }
};

}  // namespace nue::legacy::dol::test
