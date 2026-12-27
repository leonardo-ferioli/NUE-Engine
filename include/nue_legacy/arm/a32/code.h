// The one header that recompiled 32-bit code includes, after its <program>_config.h. What a line of generated code may use is here and in the headers below it.
//
//   <program>_config.h (generated)   A32_ARCH 4 | 5 | 6, A32_MODEL Pages | Flat
//   memory.h, alu.h                  memory, shifts, carries, saturation
//   media.h, vfp.h                   ARMv6 and floating point (Nintendo 3DS)
//
// Every macro can be defined before, by a port that wants something else. Compile with clang and -fno-strict-aliasing -ffp-contract=off.
//
// Whoever enters a function has written into c.r[15] the key at which the guest arrives: the function's own, or one of its landings, the places in its middle that are
// rows of the table too. A function with landings begins with a switch over them. A32_CALL and A32_TAIL_KEY write it, and a call through the table has it there already.
#pragma once
#if !defined(A32_ARCH) || !defined(A32_MODEL)
#error "the generated <program>_config.h comes before nue_legacy/arm/a32/code.h"
#endif
#include "nue_legacy/arm/a32/memory.h"
#include "nue_legacy/arm/a32/run.hpp"
#if A32_ARCH >= 6
#include "nue_legacy/arm/a32/media.h"
#include "nue_legacy/arm/a32/vfp.h"
#endif

namespace nue::legacy::arm {

// An address that bx, blx or a load takes the guest to, as a key: with bit 0 clear the state is ARM and the low bits do not count.
constexpr uint32_t a32_key(uint32_t address) { return address & 1 ? address : address & ~3u; }

inline A32Function a32_find(A32Context& c, uint32_t key) {
    const A32CacheLine& line = c.cache[a32_cache_line(key)];
    return line.key == key ? line.function : a32_find_slow(c, key);
}
// The four flags from the upper bits of a word, and nothing else of it: mrc and vmrs into r15.
inline void a32_set_nzcv(A32Context& c, uint32_t v) {
    c.n = v >> 31;
    c.z = v >> 30 & 1;
    c.c = v >> 29 & 1;
    c.v = v >> 28 & 1;
}
// Not in user and system mode: `movs pc, lr` has nothing to take the status from there.
inline bool a32_has_saved_status(const A32Context& c) { return (c.mode & kModeBits) != kModeUser && (c.mode & kModeBits) != kModeSystem; }
// Goes to c.r[15]. Comes back wherever the guest went from there.
inline void a32_dispatch(A32Context& c, uint8_t* base) {
    const uint32_t key = c.r[15];
    if (const A32Function f = a32_find(c, key)) f(c, base);
    else a32_dispatch_miss(c, base, key);
}
// A call, before and after. False: this function returns too, the guest is not coming back to it now.
inline bool a32_enter(A32Context& c, uint32_t callee, uint32_t back) {
    c.r[14] = back;
    if (c.depth == c.depth_limit) [[unlikely]] {
        c.r[15] = callee;
        c.leaving = 1;
        return false;
    }
    c.frames[c.depth++] = {back, c.r[13]};
    return true;
}
inline bool a32_back(A32Context& c, uint8_t* base, uint32_t back) {
    const bool here = (c.r[15] == back && !c.leaving) || a32_resume(c, base);
    --c.depth;
    return here;
}

}  // namespace nue::legacy::arm

#define A32_NS ::nue::legacy::arm
#define A32_M A32_NS::A32Memory::A32_MODEL
#ifndef A32_FUNC
#define A32_FUNC(name) void name([[maybe_unused]] A32_NS::A32Context& __restrict c, [[maybe_unused]] uint8_t* base)
#endif

// ---- memory
#ifndef A32_LDR
#define A32_LDR(a) A32_NS::a32_ldr<A32_M, A32_ARCH>(c, base, a)
#define A32_LDRB(a) A32_NS::a32_ldrb<A32_M>(c, base, a)
#define A32_LDRSB(a) A32_NS::a32_ldrsb<A32_M>(c, base, a)
#define A32_LDRH(a) A32_NS::a32_ldrh<A32_M, A32_ARCH>(c, base, a)
#define A32_LDRSH(a) A32_NS::a32_ldrsh<A32_M, A32_ARCH>(c, base, a)
#define A32_LD32(a) A32_NS::a32_ld32<A32_M>(c, base, a)                      // of ldm, ldrd, vldr
#define A32_STR(a, v) A32_NS::a32_str<A32_M, A32_ARCH>(c, base, a, v)
#define A32_STRB(a, v) A32_NS::a32_strb<A32_M>(c, base, a, v)
#define A32_STRH(a, v) A32_NS::a32_strh<A32_M, A32_ARCH>(c, base, a, v)
#define A32_ST32(a, v) A32_NS::a32_st32<A32_M>(c, base, a, v)
#define A32_SWP(a, v) A32_NS::a32_swp<A32_M, A32_ARCH>(c, base, a, v)
#define A32_SWPB(a, v) A32_NS::a32_swpb<A32_M>(c, base, a, v)
#endif

// ---- calls. `key`: of the callee; `back`: of the instruction after the call. The lines after them run when the guest came back
#ifndef A32_CALL
#define A32_CALL(function, key, back) do { if (!A32_NS::a32_enter(c, key, back)) return; c.r[15] = (key); function(c, base); if (!A32_NS::a32_back(c, base, back)) return; } while (0)
#define A32_CALL_KEY(key, back) do { const uint32_t a32_to = (key); if (!A32_NS::a32_enter(c, a32_to, back)) return; c.r[15] = a32_to; A32_NS::a32_dispatch(c, base); \
                                     if (!A32_NS::a32_back(c, base, back)) return; } while (0)
#endif
// A call whose callee chooses where to come back: compilers put a table behind a bl, and a helper reads it and goes to one of its places. A32_CALL_OPEN, a switch over
// A32_CAME_BACK_TO with A32_CALL_DONE in each case, then A32_CALL_CLOSE for whatever else happened.
#define A32_CALL_OPEN(function, key, back) do { if (!A32_NS::a32_enter(c, key, back)) return; c.r[15] = (key); function(c, base); } while (0)
#define A32_CALL_KEY_OPEN(key, back) do { const uint32_t a32_to = (key); if (!A32_NS::a32_enter(c, a32_to, back)) return; c.r[15] = a32_to; A32_NS::a32_dispatch(c, base); } while (0)
#define A32_CAME_BACK_TO (c.leaving ? 0u : c.r[15])
#define A32_CALL_DONE (void)--c.depth
#define A32_CALL_CLOSE(back) do { if (!A32_NS::a32_back(c, base, back)) return; } while (0)
// ---- ways out
#define A32_TAIL(function) [[clang::musttail]] return function(c, base)      // a branch to the start of another function, whose key is in c.r[15]
#define A32_TAIL_KEY(function, key) do { c.r[15] = (key); [[clang::musttail]] return function(c, base); } while (0)
#define A32_RETURN(key) do { c.r[15] = (key); return; } while (0)            // bx lr, pop {.., pc}
#define A32_JUMP(key) do { c.r[15] = (key); return; } while (0)              // to somewhere the tool does not know: the caller's check finds it
#define A32_EXCEPTION_RETURN(target) do { A32_NS::a32_exception_return(c, base, target); return; } while (0)

// ---- what leaves the guest. `next` and `here` are keys
#define A32_SVC(number, next) do { c.r[15] = (next); c.host->svc(c, base, number); if (c.r[15] != (next) || c.leaving) return; } while (0)
#ifndef A32_POLL
#define A32_POLL(cost, here) do { if ((c.budget -= (cost)) <= 0) [[unlikely]] { c.r[15] = (here); c.host->poll(c, base); if (c.r[15] != (here) || c.leaving) return; } } while (0)
#endif
// Time that passes and that somebody looks at later: at the next A32_POLL.
#define A32_SPEND(cost) (void)(c.budget -= int32_t(cost))
#define A32_MRC(cp, op1, crn, crm, op2) c.host->coprocessor_read(c, cp, op1, crn, crm, op2)
#define A32_MCR(cp, op1, crn, crm, op2, v) c.host->coprocessor_write(c, cp, op1, crn, crm, op2, v)
#define A32_UNIMPLEMENTED(address, word) do { c.host->stop(c, A32_NS::A32Stop::Unimplemented, address, word); return; } while (0)
#define A32_UNDEFINED(address, word) do { c.host->stop(c, A32_NS::A32Stop::Undefined, address, word); return; } while (0)
#define A32_SWITCH_MISS(address, index) do { c.host->stop(c, A32_NS::A32Stop::SwitchMiss, address, index); return; } while (0)
