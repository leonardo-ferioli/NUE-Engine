// Code in the form that the recompiler writes, for the tests of the boot ROM in a machine: programs that find every function through the vectors in low memory, as all of them do. Their words are in main memory from 0x8C020000.
#pragma once

#include "dreamcast/bridge/bridge_support.hpp"

inline constexpr uint32_t kParameters = 0x8C020000, kWords = 0x8C020010, kResult = 0x8C020020, kTurnsTaken = 0x8C020024, kRequest = 0x8C020028, kCalled = 0x8C02002C, kArgument = 0x8C020030, kPiece = 0x8C020038;
inline constexpr uint32_t kReader = 0x8C013000, kCallback = 0x8C013100, kLeaver = 0x8C013200, kOwnGroup = 0x8C013300, kOther = 0x8C013400;

// id = gd(0: send, 17, kParameters); do gd(2: work); while ((answer = gd(1: check, id, kWords)) == 1); *kResult = answer; return
SH_FUNC(reader) {
    SH_ENTER(0x8C013000)
    SH_STORE_U32(ctx.r[15] - 4u, ctx.pr); ctx.r[15] -= 4u;
    ctx.r[13] = 0x8C0000BCu;
    ctx.r[9] = 0u;
    ctx.r[4] = 17u; ctx.r[5] = kParameters; ctx.r[6] = 0u; ctx.r[7] = 0u;
    { const uint32_t target = SH_LOAD_U32(ctx.r[13]); ctx.pr = 0x8C013010u; ctx.cycles += 10u; SH_CALL_INDIRECT(target, 0x8C013010) }
loc_8C013010:
    ctx.r[8] = ctx.r[0];
loc_8C013012:
    ctx.r[6] = 0u; ctx.r[7] = 2u;
    { const uint32_t target = SH_LOAD_U32(ctx.r[13]); ctx.pr = 0x8C01301Au; ctx.cycles += 6u; SH_CALL_INDIRECT(target, 0x8C01301A) }
loc_8C01301A:
    ctx.r[4] = ctx.r[8]; ctx.r[5] = kWords; ctx.r[6] = 0u; ctx.r[7] = 1u;
    { const uint32_t target = SH_LOAD_U32(ctx.r[13]); ctx.pr = 0x8C013026u; ctx.cycles += 8u; SH_CALL_INDIRECT(target, 0x8C013026) }
loc_8C013026:
    ctx.r[9] += 1u;
    if (ctx.r[0] == 1u) { SH_CHECKPOINT(0x8C013012, 6) goto loc_8C013012; }
    SH_STORE_U32(kResult, ctx.r[0]);
    SH_STORE_U32(kTurnsTaken, ctx.r[9]);
    ctx.pr = SH_LOAD_U32(ctx.r[15]); ctx.r[15] += 4u;
    { const uint32_t target = ctx.pr; ctx.cycles += 8u; SH_RETURN(target) }
    SH_RESUME_BEGIN SH_RESUME_CASE(8C013010) SH_RESUME_CASE(8C013012) SH_RESUME_CASE(8C01301A) SH_RESUME_CASE(8C013026) SH_RESUME_END
}

// What a program names for the end of a piece: ++*kCalled; *kArgument = r4; the next piece goes behind this one: kPiece.address += kPiece.bytes; gd(12, *kRequest, kPiece); return
SH_FUNC(callback) {
    SH_ENTER(0x8C013100)
    SH_STORE_U32(ctx.r[15] - 4u, ctx.pr); ctx.r[15] -= 4u;
    SH_STORE_U32(kCalled, SH_LOAD_U32(kCalled) + 1u);
    SH_STORE_U32(kArgument, ctx.r[4]);
    SH_STORE_U32(kPiece, SH_LOAD_U32(kPiece) + SH_LOAD_U32(kPiece + 4u));
    ctx.r[4] = SH_LOAD_U32(kRequest); ctx.r[5] = kPiece; ctx.r[6] = 0u; ctx.r[7] = 12u;
    { const uint32_t target = SH_LOAD_U32(0x8C0000BCu); ctx.pr = 0x8C013120u; ctx.cycles += 20u; SH_CALL_INDIRECT(target, 0x8C013120) }
loc_8C013120:
    ctx.pr = SH_LOAD_U32(ctx.r[15]); ctx.r[15] += 4u;
    { const uint32_t target = ctx.pr; ctx.cycles += 4u; SH_RETURN(target) }
    SH_RESUME_BEGIN SH_RESUME_CASE(8C013120) SH_RESUME_END
}

// system(*kParameters); *kResult = r0; return
SH_FUNC(leaver) {
    SH_ENTER(0x8C013200)
    SH_STORE_U32(ctx.r[15] - 4u, ctx.pr); ctx.r[15] -= 4u;
    ctx.r[4] = SH_LOAD_U32(kParameters);
    { const uint32_t target = SH_LOAD_U32(0x8C0000E0u); ctx.pr = 0x8C013210u; ctx.cycles += 8u; SH_CALL_INDIRECT(target, 0x8C013210) }
loc_8C013210:
    SH_STORE_U32(kResult, ctx.r[0]);
    ctx.pr = SH_LOAD_U32(ctx.r[15]); ctx.r[15] += 4u;
    { const uint32_t target = ctx.pr; ctx.cycles += 4u; SH_RETURN(target) }
    SH_RESUME_BEGIN SH_RESUME_CASE(8C013210) SH_RESUME_END
}

// return r4 * 100 + r5 * 10 + r7
SH_FUNC(own_group) {
    SH_ENTER(0x8C013300)
    ctx.r[0] = ctx.r[4] * 100u + ctx.r[5] * 10u + ctx.r[7];
    { const uint32_t target = ctx.pr; ctx.cycles += 5u; SH_RETURN(target) }
    SH_RESUME_BEGIN SH_RESUME_END
}

// ++*kTurnsTaken; return
SH_FUNC(other_program) {
    SH_ENTER(0x8C013400)
    SH_STORE_U32(kTurnsTaken, SH_LOAD_U32(kTurnsTaken) + 1u);
    { const uint32_t target = ctx.pr; ctx.cycles += 5u; SH_RETURN(target) }
    SH_RESUME_BEGIN SH_RESUME_END
}

namespace {
const CodeEntry kRomEntries[] = {{0x000, 0x40, reader}, {0x100, 0x40, callback}, {0x200, 0x40, leaver}, {0x300, 0x10, own_group}, {0x400, 0x10, other_program}};
const CodeSection kRomPrograms = {"programs", 0x8C013000, 0x500, nullptr, 0, 0, 0, kRomEntries, 5, true};
}  // namespace
