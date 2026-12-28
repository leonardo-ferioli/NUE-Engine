// The one header that recompiled 64-bit code includes. What a line of generated code may use is here and in the headers below it. Every macro can be defined before, by
// a port that wants something else. Compile with clang and -fno-strict-aliasing -ffp-contract=off -fno-math-errno, with exceptions.
#pragma once
#include "nue_legacy/arm/a64/atomic.h"
#include "nue_legacy/arm/a64/crc.h"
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
#define A64_RETURN_BY(target) do { c.x[30] = (target); return; } while (0)   // ret through another register: there x30 is what the last call left, and the check looks at it
#else
#define A64_RETURNED(back) do { } while (0)
#define A64_RETURN_BY(target) return
#endif
#define A64_CALL(function, back) do { const uint64_t from = (back); c.x[30] = from; function(c); A64_RETURNED(from); } while (0)
#define A64_CALL_INDIRECT(target, back) do { const uint64_t to = (target), from = (back); c.x[30] = from; if (c.attention) [[unlikely]] c.host->yield(c); \
                                             A64_NS::a64_go(c, to); A64_RETURNED(from); } while (0)
// bl with a data word behind it: the callee reads the word through x30 and comes back behind it.
#define A64_CALL_OVER_WORD(function, back) do { const uint64_t from = (back); c.x[30] = from; function(c); A64_RETURNED(from + 4); } while (0)
#define A64_TAIL(function) [[clang::musttail]] return function(c)
// br to somewhere the tool does not know: a function, reached without keeping this one on the host's stack; or a resume point. A function with resume points of its own
// leaves its try block first, so that this may stand there too.
#define A64_JUMP(target) do { const uint64_t to = (target); if (c.attention) [[unlikely]] c.host->yield(c); \
                              if (const A64_NS::A64Function f = c.host->find(c, to)) { [[clang::musttail]] return f(c); } A64_NS::a64_go(c, to); return; } while (0)
#define A64_JUMP_HERE(target) do { A64_NS::a64_go(c, target); return; } while (0)       // the same from inside a try block, for code that a port writes by hand
// br through a jump table: a `case` for each place of this function that the table was seen to name, by its offset in the image.
#define A64_SWITCH(target, program) switch (const uint64_t offset = (target) - program##_image; offset)
#define A64_SWITCH_MISS(address) A64_STOP(SwitchMiss, address, offset)

// ---- what leaves the guest
#define A64_SVC(number) do { c.exclusive_bytes = 0; c.host->svc(c, number); if (c.attention) [[unlikely]] c.host->yield(c); } while (0)       // an exception ends a reservation
#define A64_TICKS() c.host->ticks(c)
#define A64_READ_REGISTER(which) c.host->read_register(c, which)
#define A64_WRITE_REGISTER(which, v) c.host->write_register(c, which, v)
#define A64_SPIN(address) do { if (c.attention) [[unlikely]] c.host->yield(c); c.host->spin(c, address); } while (0)      // also wfe and yield
#ifndef A64_CTR_EL0
#define A64_CTR_EL0 0x8444C004ull                                            // cache lines of 64 bytes, as the Cortex-A57 says
#define A64_DCZID_EL0 4ull                                                   // dc zva is allowed and clears 64 bytes
#endif
#define A64_STOP(why, address, what) do { c.host->stop(c, A64_NS::A64Stop::why, address, what); __builtin_unreachable(); } while (0)
