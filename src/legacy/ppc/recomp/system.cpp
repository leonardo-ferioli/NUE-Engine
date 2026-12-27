// Special registers, the machine state, traps, barriers, cache instructions. Owner: package ppc-integer. Ported from src/legacy/x360/recomp/recompiler.cpp
// (docs/THIRD_PARTY_PPC.md).
//
// A special register that has a field in the context is read and written there. Every other one is asked of the bridge by its number, because what it does is not
// the processor's alone: the decrementer interrupts, L2CR starts an invalidation, DMAL copies the locked cache.
#include "recomp/emitter.hpp"

namespace nue::legacy::ppc::tool {
namespace {

enum : uint32_t { kXer = 1, kLr = 8, kCtr = 9, kSrr0 = 26, kSrr1 = 27, kVrsave = 256, kTbl = 268, kTbu = 269, kSprg0 = 272, kUserGqr0 = 896, kGqr0 = 912, kHid2 = 920 };

// The field of the context a special register is, a number of 32 bits; "" when it has none.
std::string field(const Emitter& e, uint32_t spr) {
    if (!e.cpu.paired) return spr == kVrsave ? "ctx.vrsave" : "";       // the others belong to the system, which on the Cell is not in the guest
    if (spr == kSrr0) return "ctx.srr0";
    if (spr == kSrr1) return "ctx.srr1";
    if (spr == kHid2) return "ctx.hid2";
    if (spr - kSprg0 < 4) return fmt::format("ctx.sprg[{}]", spr - kSprg0);
    if (spr - kGqr0 < 8) return fmt::format("ctx.gqr[{}]", spr - kGqr0);
    if (e.cpu.user_gqr && spr - kUserGqr0 < 8) return fmt::format("ctx.gqr[{}]", spr - kUserGqr0);     // the same registers, where a user program may write them
    return "";
}

// 268 is the whole counter on a 64-bit processor and its low half on a 32-bit one, 269 the high half on both.
bool read_time(Emitter& e, uint32_t number) {
    if (number == kTbl && e.cpu.mode64) e.line("{}.u64 = PPC_MFTB();", e.r(e.i.rd()));
    else if (number == kTbl) e.line("{}.u64 = uint32_t(PPC_MFTB());", e.r(e.i.rd()));
    else if (number == kTbu) e.line("{}.u64 = PPC_MFTB() >> 32;", e.r(e.i.rd()));
    else return false;
    return true;
}

void read_special(Emitter& e) {
    const uint32_t spr = e.i.spr();
    const std::string to = e.r(e.i.rd());
    if (spr == kXer) e.line("{}.u64 = {}.get();", to, e.xer());
    else if (spr == kLr) e.line("{}.u64 = ctx.lr;", to);
    else if (spr == kCtr) e.line("{}.u64 = {}.u64;", to, e.ctr());
    else if (read_time(e, spr)) return;
    else if (const std::string f = field(e, spr); !f.empty()) e.line("{}.u64 = {};", to, f);
    else e.line("{}.u64 = PPC_MFSPR({});", to, spr);
}
void write_special(Emitter& e) {
    const uint32_t spr = e.i.spr();
    const std::string from = e.r(e.i.rd());
    if (spr == kXer) e.line("{}.set({}.u32);", e.xer(), from);
    else if (spr == kLr) e.line("ctx.lr = {}.u64;", from);
    else if (spr == kCtr) e.line("{}.u64 = {}.u64;", e.ctr(), from);
    else if (const std::string f = field(e, spr); !f.empty()) e.line("{} = {}.u32;", f, from);
    else e.line("PPC_MTSPR({}, {}.u32);", spr, from);
}

// The bridge sees the old value and finds the new one in the context: that is where the guest turns interrupts off and on.
void write_msr(Emitter& e, const std::string& value) { e.line("{{ const uint32_t old = ctx.msr; ctx.msr = {}; PPC_MSR_CHANGED(old); }}", value); }

// TO: 16 less, 8 greater, 4 equal, 2 less and 1 greater as unsigned numbers.
void trap(Emitter& e, int bits, bool with_immediate) {
    const uint32_t to = e.i.rd();
    const std::string left = e.r(e.i.ra()), right = with_immediate ? "" : e.r(e.i.rb());
    const auto test = [&](const char* sign, const char* op) {
        const std::string value = with_immediate ? fmt::format("{}int{}_t({})", *sign == 'u' ? "u" : "", bits, e.immediate()) : fmt::format("{}.{}{}", right, sign, bits);
        return fmt::format("{}.{}{} {} {}", left, sign, bits, op, value);
    };
    std::string condition;
    const auto add = [&](uint32_t bit, const char* sign, const char* op) { if (to & bit) condition += (condition.empty() ? "" : " || ") + test(sign, op); };
    if (to == 0) return;
    if (to == 31) { e.line("PPC_TRAP({});", e.place(e.i.address)); return; }
    add(16, "s", "<");
    add(8, "s", ">");
    add(4, "s", "==");
    add(2, "u", "<");
    add(1, "u", ">");
    e.line("if ({}) PPC_TRAP({});", condition, e.place(e.i.address));
}
}  // namespace

bool emit_system(Emitter& e) {
    const Insn& i = e.i;
    switch (i.op) {
        case Op::mfspr: read_special(e); return true;
        case Op::mtspr: write_special(e); return true;
        case Op::mftb: return read_time(e, i.spr());
        case Op::mfmsr: e.line("{}.u64 = ctx.msr;", e.r(i.rd())); return true;
        case Op::mtmsr: write_msr(e, e.r(i.rd()) + ".u32"); return true;
        case Op::mtmsrd:                                                // with L only EE and RI
            write_msr(e, i.bits(15, 16) ? fmt::format("({}.u32 & 0x8002) | (ctx.msr & ~0x8002u)", e.r(i.rd())) : e.r(i.rd()) + ".u32");
            return true;
        case Op::sc: e.line("PPC_SYSCALL();"); return true;
        case Op::rfi: e.line("PPC_RFI();"); e.line("return;"); return true;
        case Op::tw: trap(e, 32, false); return true;
        case Op::twi: trap(e, 32, true); return true;
        case Op::td: trap(e, 64, false); return true;
        case Op::tdi: trap(e, 64, true); return true;

        case Op::isync: e.line("PPC_ISYNC();"); return true;
        case Op::eieio: e.line("PPC_EIEIO();"); return true;
        case Op::sync: e.line("PPC_{}();", i.bits(9, 11) == 1 && e.cpu.mode64 ? "LWSYNC" : "SYNC"); return true;       // 0 sync, 1 lwsync, 2 ptesync

        // The caches are not there: memory is always up to date, and hints have nothing to speed up. The block that dcbz clears is in load_store.cpp.
        case Op::dcbf: case Op::dcbi: case Op::dcbst: case Op::dcbt: case Op::dcbtst: case Op::icbi: return true;

        // Segments, translation tables, the external control port and the return of a 64-bit system: no console's guest needs them to run. The debugger that Nintendo's
        // SDK links into games has them, so they are no error of the translation; whoever gets there is told which one it was.
        case Op::mfsr: case Op::mfsrin: case Op::mtsr: case Op::mtsrin: case Op::mtsrd: case Op::mtsrdin: case Op::slbia: case Op::slbie: case Op::tlbie: case Op::tlbsync:
        case Op::eciwx: case Op::ecowx: case Op::rfid:
            e.stop("Unimplemented", i.address, text(i));
            return true;
        default: return false;
    }
}

}  // namespace nue::legacy::ppc::tool
