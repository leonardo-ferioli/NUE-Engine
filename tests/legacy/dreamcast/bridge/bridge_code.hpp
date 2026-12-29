// Small programs in the form of generated code, with the time that each piece costs. The words they work on are in main memory from 0x8C020000.
#pragma once

#include "bridge_support.hpp"

inline constexpr uint32_t kTurns = 0x8C020000, kHandled = 0x8C020004, kDepth = 0x8C020008, kDeepest = 0x8C02000C, kFlag = 0x8C020010, kSeen = 0x8C020014, kTrace = 0x8C020018;
inline constexpr uint32_t kInterruptVector = 0x8C00FA00, kGeneralVector = 0x8C00F500;                     // VBR is 0x8C00F400 when a program begins

// for (;;) ++turns;                                               ten cycles a turn
SH_FUNC(sub_8C010000) {
    SH_ENTER(0x8C010000)
    SH_CHECKPOINT(0x8C010000, 0)
loc_8C010002:
    SH_STORE_U32(kTurns, SH_LOAD_U32(kTurns) + 1u);
    SH_CHECKPOINT(0x8C010002, 10)
    goto loc_8C010002;
    SH_RESUME_BEGIN SH_RESUME_CASE(8C010002) SH_RESUME_END
}

// The shortest handler: ++handled; rte.                           20 cycles
SH_FUNC(quick_handler) {
    SH_ENTER(0x8C00FA00)
    SH_STORE_U32(kHandled, SH_LOAD_U32(kHandled) + 1u);
    ctx.cycles += 20u;
    { const uint32_t target = SH_LEAVE_EXCEPTION(); SH_RETURN(target) }
    SH_RESUME_BEGIN SH_RESUME_END
}

// A handler that lets others in: it saves where it came from on the stack, unblocks with the mask at 8, works for ten turns of 10 cycles, blocks again and returns.
SH_FUNC(patient_handler) {
    SH_ENTER(0x8C00FA00)
    SH_STORE_U32(ctx.r[15] - 4u, ctx.spc); ctx.r[15] -= 4u;
    SH_STORE_U32(ctx.r[15] - 4u, ctx.ssr); ctx.r[15] -= 4u;
    SH_STORE_U32(kDepth, SH_LOAD_U32(kDepth) + 1u);
    if (SH_LOAD_U32(kDepth) > SH_LOAD_U32(kDeepest)) SH_STORE_U32(kDeepest, SH_LOAD_U32(kDepth));
    SH_STORE_U32(ctx.r[15] - 4u, 10u); ctx.r[15] -= 4u;
    SH_WRITE_SR(kSrMd | 0x80u);
    ctx.cycles += 10u;
    SH_SR_WRITTEN(0x8C00FA10)
loc_8C00FA10:
    {
        const uint32_t left = SH_LOAD_U32(ctx.r[15]) - 1u;
        SH_STORE_U32(ctx.r[15], left);
        if (left != 0u) { SH_CHECKPOINT(0x8C00FA10, 10) goto loc_8C00FA10; }
    }
    ctx.r[15] += 4u;
    SH_WRITE_SR(kSrMd | kSrRb | kSrBl | kSrMask);
    ctx.cycles += 10u;
    SH_SR_WRITTEN(0x8C00FA20)
loc_8C00FA20:
    SH_STORE_U32(kDepth, SH_LOAD_U32(kDepth) - 1u);
    SH_STORE_U32(kHandled, SH_LOAD_U32(kHandled) + 1u);
    ctx.ssr = SH_LOAD_U32(ctx.r[15]); ctx.r[15] += 4u;
    ctx.spc = SH_LOAD_U32(ctx.r[15]); ctx.r[15] += 4u;
    { const uint32_t target = SH_LEAVE_EXCEPTION(); SH_RETURN(target) }
    SH_RESUME_BEGIN SH_RESUME_CASE(8C00FA10) SH_RESUME_CASE(8C00FA20) SH_RESUME_END
}

// for (;;) { sleep; ++turns; }                                    five cycles a turn, and the time asleep
SH_FUNC(sub_8C010100) {
    SH_ENTER(0x8C010100)
loc_8C010102:
    ctx.cycles += 2u;
    SH_SLEEP(0x8C010104)
loc_8C010104:
    SH_STORE_U32(kTurns, SH_LOAD_U32(kTurns) + 1u);
    SH_CHECKPOINT(0x8C010102, 3)
    goto loc_8C010102;
    SH_RESUME_BEGIN SH_RESUME_CASE(8C010102) SH_RESUME_CASE(8C010104) SH_RESUME_END
}

namespace {
const CodeEntry kTurnsEntries[] = {{0, 0x10, sub_8C010000}}, kQuickEntries[] = {{0, 0x10, quick_handler}}, kPatientEntries[] = {{0, 0x30, patient_handler}}, kSleepEntries[] = {{0, 0x10, sub_8C010100}};
[[maybe_unused]] const CodeSection kTurnsProgram = {"turns", 0x8C010000, 0x10, nullptr, 0, 0, 0, kTurnsEntries, 1, true};
[[maybe_unused]] const CodeSection kQuickHandler = {"quick", kInterruptVector, 0x10, nullptr, 0, 0, 0, kQuickEntries, 1, true};
[[maybe_unused]] const CodeSection kPatientHandler = {"patient", kInterruptVector, 0x30, nullptr, 0, 0, 0, kPatientEntries, 1, true};
[[maybe_unused]] const CodeSection kSleepProgram = {"sleep", 0x8C010100, 0x10, nullptr, 0, 0, 0, kSleepEntries, 1, true};
}  // namespace
