// Coprocessor 0 as the console's processor has it: a status register, a cause, the address of the last exception, and registers for debuggers. There is no address translation.
//
// The isolated cache. While bit 16 of the status register is set, stores go to the instruction cache and not to memory: a program that loaded code empties the cache by writing zeros to 4 KiB of addresses from 0
// on, with that bit set (the kernel's FlushCache, and copies of it in games). The recompiled code of such a loop writes to memory like any other, so the machine puts those 4 KiB aside when the bit is set and
// back when it is cleared. What the program does then means that new code is in place: every overlay is looked for.
#include "nue_legacy/ps1/bridge/machine.hpp"

#include "nue/core.h"

#include <cstring>

namespace nue::legacy::ps1 {

namespace {
constexpr uint32_t kCacheBytes = 0x1000;
constexpr uint32_t kCauseLine = 1u << 10, kCauseSoftware = 3u << 8;
constexpr uint32_t kProcessor = 2;                                           // PRID: what every console answers
constexpr uint64_t kSaid = uint64_t(1) << 40;                                // the messages of this file, apart from those about addresses
enum Register : unsigned { kBreakAddress = 3, kBreakData = 5, kJumpDestination = 6, kDebugControl = 7, kBadAddress = 8, kBreakDataMask = 9, kBreakAddressMask = 11, kStatus = 12, kCause = 13, kEpc = 14, kPrid = 15, kCondition = 32 };

constexpr bool for_debuggers(unsigned reg) { return reg == kBreakAddress || reg == kBreakData || reg == kDebugControl || reg == kBreakDataMask || reg == kBreakAddressMask; }
}  // namespace

uint64_t Machine::cop0_read(Context& ctx, unsigned reg) {
    switch (reg) {
    case kStatus: return ctx.cop0_status;
    case kCause: return (ctx.cop0_cause & ~kCauseLine) | (pending() ? kCauseLine : 0u);          // the line as it is now, not as it was when the exception came
    case kEpc: return ctx.cop0_epc;
    case kPrid: return kProcessor;
    case kJumpDestination: case kBadAddress: return 0;                                             // left by exceptions that do not happen here
    default: break;
    }
    if (for_debuggers(reg)) return debug_[reg];
    if (first_time(kSaid | reg)) {
        if (reg == kCondition) nue_log_write(NUE_LOG_WARN, "ps1.bridge", nullptr, 0, "bc0f or bc0t before %08X: nothing is connected to that line, it reads as false", mips::lo32(ctx.r[31]));
        else nue_log_write(NUE_LOG_WARN, "ps1.bridge", nullptr, 0, "register %u of coprocessor 0 is read, which the console does not have: 0 (from the function that returns to %08X)", reg, mips::lo32(ctx.r[31]));
    }
    return 0;
}

void Machine::cop0_write(Context& ctx, unsigned reg, uint64_t value) {
    const uint32_t v = uint32_t(value);
    if (reg == kStatus) {
        ctx.cop0_status = v;
        if ((v & kStatusIsolate) && isolated_.empty()) {
            isolated_.assign(base(), base() + kCacheBytes);
        } else if (!(v & kStatusIsolate) && !isolated_.empty()) {
            std::memcpy(base(), isolated_.data(), kCacheBytes);
            isolated_.clear();
            code_written(0, kRamBytes);
        }
        let_through(ctx);
    } else if (reg == kCause) {
        ctx.cop0_cause = (ctx.cop0_cause & ~kCauseSoftware) | (v & kCauseSoftware);
        if ((v & kCauseSoftware) && first_time(kSaid | 100)) nue_log_write(NUE_LOG_WARN, "ps1.bridge", nullptr, 0, "the program asks for a software interrupt (cause %03X), which is not delivered", v & kCauseSoftware);
    } else if (for_debuggers(reg)) {
        debug_[reg] = v;
        if (reg == kDebugControl && (v & 0xFF800000u) && first_time(kSaid | 101)) nue_log_write(NUE_LOG_INFO, "ps1.bridge", nullptr, 0, "the program sets a hardware breakpoint (%08X): the registers keep their values, and it never hits", v);
    } else if (first_time(kSaid | (200 + reg))) {
        nue_log_write(NUE_LOG_WARN, "ps1.bridge", nullptr, 0, "%08X is written to register %u of coprocessor 0, which cannot be written (from the function that returns to %08X)", v, reg, mips::lo32(ctx.r[31]));
    }
}

void Machine::cop0(Context& ctx, uint8_t*, uint32_t pc, uint32_t word) {
    if (word != 0x42000010) mips::fatal("ps1: the coprocessor 0 operation %08X at %08X is an invalid instruction on this console", word, pc);
    // rfe. The kernel may keep the status register in a control block of its own and pops it there; when it leaves ours alone it is popped here.
    const uint32_t before = ctx.cop0_status;
    if (kernel_) kernel_->return_from_exception(ctx);
    if (ctx.cop0_status == before) ctx.cop0_status = status_popped(before);
    let_through(ctx);
}

}  // namespace nue::legacy::ps1
