// The one header the recompiler's output includes, after its x86_config.h. A line of generated code uses what is here and in the headers below it.
//
//   x86_config.h (generated)   X86_HIGH, X86_ALIAS, X86_ALIAS_SIZE, X86_ALIAS_TO (memory.h), options that change a macro
//   context.h flags.h memory.h calls.h resume.hpp       registers, flags, memory, calls
//   ops_*.h x87.h mmx.h sse.h                           one header per family of instructions
//
// Compile it with clang, C++ exceptions on, -fno-strict-aliasing -ffp-contract=off.
#pragma once
#ifndef X86_CONFIG_H_INCLUDED
#error "the generated x86_config.h comes before nue_legacy/x86/code.h"
#endif
#include "nue_legacy/x86/calls.h"
#include "nue_legacy/x86/mmx.h"
#include "nue_legacy/x86/module.h"
#include "nue_legacy/x86/ops_arith.h"
#include "nue_legacy/x86/ops_atomic.h"
#include "nue_legacy/x86/ops_bits.h"
#include "nue_legacy/x86/ops_flags.h"
#include "nue_legacy/x86/ops_muldiv.h"
#include "nue_legacy/x86/ops_shift.h"
#include "nue_legacy/x86/ops_stack.h"
#include "nue_legacy/x86/ops_string.h"
#include "nue_legacy/x86/ops_system.h"
#include "nue_legacy/x86/resume.hpp"
#include "nue_legacy/x86/sse.h"
#include "nue_legacy/x86/x87.h"

#define X86_FUNC(name) void name([[maybe_unused]] ::nue::legacy::x86::X86Context& __restrict ctx, [[maybe_unused]] uint8_t* base)

// ---- memory: T is uint8_t, uint16_t, uint32_t, uint64_t, float, double or X86Xmm. The value to store comes last and may have commas: x86_add<0x8D5u, uint32_t>(f, ...)
#define X86_LOAD(T, a) ::nue::legacy::x86::x86_load<T>(ctx, base, a)
#define X86_STORE(T, a, ...) ::nue::legacy::x86::x86_store<T>(ctx, base, a, __VA_ARGS__)
#define X86_RAM_LOAD(T, a) ::nue::legacy::x86::x86_ram_load<T>(base, a)
#define X86_RAM_STORE(T, a, ...) ::nue::legacy::x86::x86_ram_store<T>(base, a, __VA_ARGS__)
#define X86_HW_LOAD(T, a) ::nue::legacy::x86::x86_hw_load<T>(ctx, base, a)
#define X86_HW_STORE(T, a, ...) ::nue::legacy::x86::x86_hw_store<T>(ctx, base, a, __VA_ARGS__)
#define X86_PUSH32(v) ::nue::legacy::x86::x86_push32(ctx, base, v)
#define X86_POP32() ::nue::legacy::x86::x86_pop32(ctx, base)
#define X86_PUSH16(v) ::nue::legacy::x86::x86_push16(ctx, base, v)
#define X86_POP16() ::nue::legacy::x86::x86_pop16(ctx, base)

// ---- calls. The return address is pushed first: X86_PUSH32(0x0001141Eu); X86_CALL(game_000113B0);
#define X86_CALL(name) name(ctx, base)
#define X86_CALL_ADDRESS(a) ::nue::legacy::x86::x86_call(ctx, base, a)                // pointers, imports, functions the port replaces, tail jumps
#define X86_RETURN_TO(a) ::nue::legacy::x86::x86_return_to(ctx, base, a)              // a ret to an address the function pushed itself

// ---- a backward branch, and the end of sti and popfd: the compiler reads memory again, and the machine gets its turn if it asked for it
#define X86_SAFEPOINT() do { __asm__ __volatile__("" ::: "memory"); \
    if (ctx.pending.load(std::memory_order_relaxed)) [[unlikely]] ::nue::legacy::x86::x86_safepoint_slow(ctx, base); } while (0)

// ---- what leaves the guest
#define X86_TRAP(address, why) ctx.machine->trap(ctx, address, why)
#define X86_RAISE(address, status) ctx.machine->raise(ctx, address, status)
#define X86_INTERRUPT(address, vector) ctx.machine->interrupt(ctx, address, vector)
#define X86_PRIVILEGED(address, text) ctx.machine->privileged(ctx, address, text)
#define X86_PORT_IN(port, bytes) ctx.machine->port_in(ctx, port, bytes)
#define X86_PORT_OUT(port, bytes, v) ctx.machine->port_out(ctx, port, bytes, v)
