// The one header that recompiled 64-bit code includes. What a line of generated code may use is here and in the headers below it. Every macro can be defined before, by
// a port that wants something else. Compile with clang and -fno-strict-aliasing -ffp-contract=off -fno-math-errno, with exceptions.
#pragma once
#include "nue_legacy/arm/a64/integer.h"
#include "nue_legacy/arm/a64/memory.h"
#include "nue_legacy/arm/a64/run.hpp"
#include "nue_legacy/arm/a64/float.h"
#include "nue_legacy/arm/a64/simd.h"

#define A64_NS ::nue::legacy::arm
#ifndef A64_FUNC
#define A64_FUNC(name) void name([[maybe_unused]] A64_NS::A64Context& __restrict c)
#endif
#define A64_IMAGE(program, offset) (program##_image + (offset))             // an address of the module: adr, adrp, literals, return addresses

// ---- memory
#ifndef A64_LOAD8
#define A64_LOAD8(a) A64_NS::a64_load<uint8_t>(a)
#define A64_LOAD16(a) A64_NS::a64_load<uint16_t>(a)
#define A64_LOAD32(a) A64_NS::a64_load<uint32_t>(a)
#define A64_LOAD64(a) A64_NS::a64_load<uint64_t>(a)
#define A64_LOAD128(a) A64_NS::a64_load128(a)
#define A64_STORE8(a, v) A64_NS::a64_store<uint8_t>(a, uint8_t(v))
#define A64_STORE16(a, v) A64_NS::a64_store<uint16_t>(a, uint16_t(v))
#define A64_STORE32(a, v) A64_NS::a64_store<uint32_t>(a, uint32_t(v))
#define A64_STORE64(a, v) A64_NS::a64_store<uint64_t>(a, uint64_t(v))
#define A64_STORE128(a, v) A64_NS::a64_store128(a, v)
#endif

// ---- calls. x30 is written although nothing here reads it: the callee saves it, and the guest's unwinder and stack traces read it
#ifdef A64_CHECK_RETURNS                                                     // on in the tests: a callee that did not come back where it was called from
#define A64_RETURNED(back) do { if (c.x[30] != (back)) [[unlikely]] c.host->stop(c, A64_NS::A64Stop::BadReturn, back, c.x[30]); } while (0)
#else
#define A64_RETURNED(back) do { } while (0)
#endif
#define A64_CALL(function, back) do { const uint64_t from = (back); c.x[30] = from; function(c); A64_RETURNED(from); } while (0)
#define A64_CALL_INDIRECT(target, back) do { const uint64_t to = (target), from = (back); c.x[30] = from; if (c.attention) [[unlikely]] c.host->yield(c); \
                                             A64_NS::a64_go(c, to); A64_RETURNED(from); } while (0)
#define A64_TAIL(function) [[clang::musttail]] return function(c)
// br to somewhere the tool does not know: a function, reached without keeping this one on the host's stack; or a resume point. Inside a try block (a function with resume
// points) the tool writes A64_JUMP_HERE.
#define A64_JUMP(target) do { const uint64_t to = (target); if (c.attention) [[unlikely]] c.host->yield(c); \
                              if (const A64_NS::A64Function f = c.host->find(c, to)) { [[clang::musttail]] return f(c); } A64_NS::a64_go(c, to); return; } while (0)
#define A64_JUMP_HERE(target) do { A64_NS::a64_go(c, target); return; } while (0)

// ---- what leaves the guest
#define A64_SVC(number) do { c.host->svc(c, number); if (c.attention) [[unlikely]] c.host->yield(c); } while (0)
#define A64_TICKS() c.host->ticks(c)
#define A64_READ_REGISTER(which) c.host->read_register(c, which)
#define A64_WRITE_REGISTER(which, v) c.host->write_register(c, which, v)
#define A64_SPIN(address) c.host->spin(c, address)
#define A64_STOP(why, address, what) do { c.host->stop(c, A64_NS::A64Stop::why, address, what); __builtin_unreachable(); } while (0)
