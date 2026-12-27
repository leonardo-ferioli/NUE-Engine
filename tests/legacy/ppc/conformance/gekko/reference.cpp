#include "conformance/gekko/reference.hpp"

#include "pch.h"

Gekko::GekkoCore* Core = nullptr;

namespace Gekko {
CpuStats stats;

uint64_t GekkoCore::Read(uint32_t address, uint32_t bytes) {
    if (address > nue::legacy::ppc::test::kMemoryBytes - bytes) { outside = true; return 0; }
    uint64_t v = 0;
    for (uint32_t k = 0; k < bytes; ++k) v = v << 8 | memory[address + k];
    return v;
}
void GekkoCore::Write(uint32_t address, uint64_t value, uint32_t bytes) {
    if (address > nue::legacy::ppc::test::kMemoryBytes - bytes) { outside = true; return; }
    for (uint32_t k = 0; k < bytes; ++k) memory[address + k] = uint8_t(value >> (8 * (bytes - 1 - k)));
}
void Cache::Zero(uint32_t address) {
    address &= ~31u;
    for (uint32_t k = 0; k < 32; k += 4) core->Write(address + k, 0, 4);
}
}  // namespace Gekko

void Debug::Halt(const char*, ...) { Core->halted = true; }

namespace nue::legacy::ppc::test {
namespace {
using Gekko::GekkoCore;

void put(GekkoCore& c, const State& s, uint32_t address) {
    GekkoRegs& g = c.regs;
    for (uint32_t n = 0; n < 32; ++n) {
        g.gpr[n] = s.r[n];
        g.fpr[n].uval = s.f[n][0];
        g.ps1[n].uval = s.f[n][1];
    }
    g.cr = s.cr;
    g.fpscr = s.fpscr;
    g.msr = s.msr;
    g.pc = address;
    g.tb.uval = uint64_t(kTimeHigh) << 32 | kTimeLow;
    g.spr[Gekko::XER] = s.xer;
    g.spr[Gekko::LR] = s.lr;
    g.spr[Gekko::CTR] = s.ctr;
    g.spr[Gekko::HID2] = s.hid2;
    for (uint32_t n = 0; n < 8; ++n) g.spr[Gekko::GQRs + n] = s.gqr[n];
    for (uint32_t n = 0; n < 2; ++n) g.spr[Gekko::SRR0 + n] = s.srr[n];
    for (uint32_t n = 0; n < 4; ++n) g.spr[Gekko::SPRG0 + n] = s.sprg[n];
    for (uint32_t n = 0; n < kBridgeSprCount; ++n) g.spr[kBridgeSprs[n]] = s.bridge[n];
    c.RESERVE = s.reserved != 0;
    c.RESERVE_ADDR = s.reserved_address;
    c.exception = c.halted = c.outside = false;
    c.raised = {};
    c.PrCause = Gekko::PrivilegedCause::None;
}
void get(const GekkoCore& c, State& s) {
    const GekkoRegs& g = c.regs;
    for (uint32_t n = 0; n < 32; ++n) {
        s.r[n] = g.gpr[n];
        s.f[n][0] = g.fpr[n].uval;
        s.f[n][1] = g.ps1[n].uval;
    }
    s.cr = g.cr;
    s.fpscr = g.fpscr;
    s.msr = g.msr;
    s.xer = g.spr[Gekko::XER];
    s.lr = g.spr[Gekko::LR];
    s.ctr = g.spr[Gekko::CTR];
    s.hid2 = g.spr[Gekko::HID2];
    for (uint32_t n = 0; n < 8; ++n) s.gqr[n] = g.spr[Gekko::GQRs + n];
    for (uint32_t n = 0; n < 2; ++n) s.srr[n] = g.spr[Gekko::SRR0 + n];
    for (uint32_t n = 0; n < 4; ++n) s.sprg[n] = g.spr[Gekko::SPRG0 + n];
    for (uint32_t n = 0; n < kBridgeSprCount; ++n) s.bridge[n] = g.spr[kBridgeSprs[n]];
    s.reserved = c.RESERVE;
    s.reserved_address = c.RESERVE_ADDR;
    if (c.exception && c.raised == Gekko::Exception::EXCEPTION_SYSTEM_CALL) s.event = kSystemCall;
    if (c.exception && c.raised == Gekko::Exception::EXCEPTION_PROGRAM && c.PrCause == Gekko::PrivilegedCause::Trap) s.event = kTrap;
}
}  // namespace

Outcome run_reference(uint32_t word, uint32_t address, State& state, uint8_t* memory) {
    static GekkoCore core;                                              // static: the interpreter counts on a cache of decoded instructions that begins empty
    static Gekko::Interpreter interpreter(&core);
    Core = &core;
    core.memory = memory;
    put(core, state, address);
    interpreter.ExecuteDecoded(address, word);
    get(core, state);
    return {!core.halted && (!core.exception || state.event != kNoEvent), core.outside, core.regs.pc};
}

}  // namespace nue::legacy::ppc::test
