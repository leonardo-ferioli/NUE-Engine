// Included by every file that nue_mips_recomp writes: the words that the generated code is written in.
//
// The generated `<name>.h` defines MIPS_CONTEXT (R3000Context, ...), MIPS_MODULE_PREFIX and, when asked, MIPS_CHECKED_RETURNS, then includes the console's header (the key
// `runtime_header` of the configuration), which defines MIPS_MEMORY and whatever it wants to answer itself, and then this file, which gives everything else its default.
// Every macro is under #ifndef, so a port can replace any of them from its own runtime header.
//
// A function, as the tool writes it:
//
//   MIPS_WEAK_FUNC(sub_80012340) { sub_80012340_original(ctx, base); }            the port replaces sub_X; sub_X_original stays callable
//   MIPS_FUNC(sub_80012340_original) {
//       MIPS_ENTER(0x80012340)
//       set32(ctx.r[29], lo32(ctx.r[29]) - 24u);                                  // 80012340: addiu sp, sp, -24
//       MIPS_RAM_STORE_U32(lo32(ctx.r[29]) + 20u, lo32(ctx.r[31]));               // 80012344: sw ra, 20(sp)
//       set32(ctx.r[31], 0x80012350u); set32(ctx.r[4], lo32(ctx.r[16]));          // 80012348: jal 80014000 (link, then the delay slot)
//       MIPS_CALL(sub_80014000, 0x80014000, 0x80012350)
//   loc_80012350:
//       ...
//       MIPS_RETURN(lo32(ctx.r[31]))
//       MIPS_RESUME_BEGIN MIPS_RESUME_CASE(80012350) ... MIPS_RESUME_END           only with checked returns
//   }
#pragma once

#ifndef MIPS_CONTEXT
#error "recomp.h is included by the header that nue_mips_recomp writes, which defines MIPS_CONTEXT"
#endif

#include "nue_legacy/mips/function_table.hpp"
#include "nue_legacy/mips/memory.hpp"
#include "nue_legacy/mips/rounding.hpp"

using namespace nue::legacy::mips;          // generated files contain nothing but generated code

#ifndef MIPS_MEMORY
#define MIPS_MEMORY ::nue::legacy::mips::FlatMemory
#endif

// ---- functions
#define MIPS_PROTOTYPE(name) void name(MIPS_CONTEXT& __restrict ctx, uint8_t* base)
#define MIPS_DECLARE(name) extern "C" MIPS_PROTOTYPE(name);
#define MIPS_FUNC(name) extern "C" MIPS_PROTOTYPE(name)
#ifdef _MSC_VER
#ifdef __clang__
#define MIPS_WEAK_FUNC(name) extern "C" __attribute__((weak, noinline)) MIPS_PROTOTYPE(name)
#else
#define MIPS_WEAK_FUNC(name) extern "C" __declspec(noinline) MIPS_PROTOTYPE(name)      // no weak functions: nothing can be replaced
#endif
#else
#define MIPS_WEAK_FUNC(name) extern "C" __attribute__((weak, noinline)) MIPS_PROTOTYPE(name)
#endif

// ---- control
#ifdef MIPS_CHECKED_RETURNS
#define MIPS_ENTER(address) if (ctx.pc != uint32_t(address)) goto resume;
#define MIPS_EXPECT(address) if (ctx.pc != uint32_t(address)) [[unlikely]] goto resume;
#define MIPS_RESUME_BEGIN resume: switch (ctx.pc) {
#define MIPS_RESUME_CASE(hex) case 0x##hex##u: ++ctx.resumed; goto loc_##hex;
// In the place of MIPS_RESUME_BEGIN, with the function's first address: the same memory is seen at several addresses (a cached and an uncached view), programs call code through the other one, and the table finds
// the function by the bits of code_mask. Those bits decide here too; the rest is taken from the address the code was linked for. `hex` is a label of the function.
#define MIPS_RESUME_AT(hex) resume: switch ((ctx.pc & MIPS_MEMORY::code_mask) | (0x##hex##u & ~MIPS_MEMORY::code_mask)) { MIPS_RESUME_CASE(hex)
#define MIPS_RESUME_END default: return; }
#else
#define MIPS_ENTER(address)
#define MIPS_EXPECT(address)
#define MIPS_RESUME_BEGIN
#define MIPS_RESUME_CASE(hex)
#define MIPS_RESUME_AT(hex)
#define MIPS_RESUME_END
#endif

#define MIPS_LOOKUP(target) (::nue::legacy::mips::lookup<MIPS_MEMORY::code_mask>(ctx, target))
// Around whatever goes to the host: its code runs in its own rounding mode (rounding.hpp). Nothing for a processor whose programs do not choose one. Host functions behind a call do it themselves (abi.hpp).
#define MIPS_HOST(call) { leave_guest(ctx); call; enter_guest(ctx); }
// A jump to another function takes the place of this one. Programs exist that only ever jump (coroutines, state machines), and they must not use up the host's stack, in a debug build either.
#if defined(__clang__)
#define MIPS_LEAVE_TO(function) [[clang::musttail]] return function(ctx, base);
#else
#define MIPS_LEAVE_TO(function) { function(ctx, base); return; }
#endif
#define MIPS_CALL(function, target, back) { ctx.pc = uint32_t(target); function(ctx, base); MIPS_EXPECT(back) }                                          // jal
#define MIPS_CALL_INDIRECT(target, back) { const uint32_t to_ = (target); ctx.pc = to_; MIPS_LOOKUP(to_)(ctx, base); MIPS_EXPECT(back) }                 // jalr
#define MIPS_CALL_IMPORT(slots, index, stub, back) { ctx.pc = uint32_t(stub); (slots)[index](ctx, base); MIPS_EXPECT(back) }                             // jal to an import
#define MIPS_TAIL_CALL(function, target) { ctx.pc = uint32_t(target); MIPS_LEAVE_TO(function) }                                                         // j to another function
#define MIPS_JUMP_INDIRECT(target) { const uint32_t to_ = (target); ctx.pc = to_; MIPS_LEAVE_TO(MIPS_LOOKUP(to_)) }                                      // jr, not a return
// The same as the tool writes it in code with checked returns: where no function begins, the address goes back to the caller. It may be the way back, kept in a register that nobody could follow; if it is not, somebody
// further out has the label, and in the end FunctionTable::run asks the table and then Host::missing.
#ifdef MIPS_CHECKED_RETURNS
#define MIPS_GO(target) { const uint32_t to_ = (target); ctx.pc = to_; const auto function_ = MIPS_LOOKUP(to_); if (function_ == &::nue::legacy::mips::missing_function<MIPS_CONTEXT>) return; MIPS_LEAVE_TO(function_) }
#else
#define MIPS_GO(target) MIPS_JUMP_INDIRECT(target)
#endif
#define MIPS_RETURN(target) { ctx.pc = (target); return; }                                                                                             // jr ra

// Taken before a jump backwards (and at the start of a function), with the cost of the code since the last one; `at` is the label it goes on from. In the output only when the
// configuration asks for checkpoints.
#ifndef MIPS_CHECKPOINT
#define MIPS_CHECKPOINT(at, cycles) if ((ctx.slice->left -= (cycles)) < 0) [[unlikely]] { ctx.pc = uint32_t(at); MIPS_HOST(ctx.host->checkpoint(ctx, base)) MIPS_EXPECT(at) }
#endif

// How the tool charges time. A function made with checkpoints counts the cost of the pieces it runs in a local variable, `int64_t spent_`, which costs an addition to a register, and hands it over where it calls,
// leaves or goes backwards. So a function with many branches pays for the ones it took.
#ifndef MIPS_SPEND
#define MIPS_SPEND() { ctx.slice->left -= spent_; spent_ = 0; }                                             // before a call, and before the function is left
#define MIPS_LOOP(at) { const int64_t cost_ = spent_; spent_ = 0; MIPS_CHECKPOINT(at, cost_) }              // before a jump backwards to `at`
// A loop with nothing in it waits for an interrupt: the time goes on to the end of the slice, where the next thing happens, instead of turn by turn.
#define MIPS_IDLE(at) { if (ctx.slice->left > 0) ctx.slice->left = 0; spent_ = 0; MIPS_CHECKPOINT(at, 1) }
#endif

// ---- memory: any address, an address known to be memory, an address known to be a device
#ifndef MIPS_LOAD
#define MIPS_LOAD(T, address) (::nue::legacy::mips::load<MIPS_MEMORY, T>(ctx, base, (address)))
#define MIPS_STORE(T, address, value) (::nue::legacy::mips::store<MIPS_MEMORY, T>(ctx, base, (address), T(value)))
#define MIPS_RAM_LOAD(T, address) (::nue::legacy::mips::load_memory<MIPS_MEMORY, T>(base, (address)))
#define MIPS_RAM_STORE(T, address, value) (::nue::legacy::mips::store_memory<MIPS_MEMORY, T>(base, (address), T(value)))
#define MIPS_DEVICE_LOAD(T, address) (T(ctx.host->device_read(ctx, (address), sizeof(T))))
#define MIPS_DEVICE_STORE(T, address, value) (ctx.host->device_write(ctx, (address), uint64_t(T(value)), sizeof(T)))
#endif
#define MIPS_LOAD_U8(a) MIPS_LOAD(uint8_t, a)
#define MIPS_LOAD_U16(a) MIPS_LOAD(uint16_t, a)
#define MIPS_LOAD_U32(a) MIPS_LOAD(uint32_t, a)
#define MIPS_LOAD_U64(a) MIPS_LOAD(uint64_t, a)
#define MIPS_LOAD_U128(a) (::nue::legacy::mips::load128<MIPS_MEMORY>(ctx, base, (a)))
#define MIPS_STORE_U8(a, v) MIPS_STORE(uint8_t, a, v)
#define MIPS_STORE_U16(a, v) MIPS_STORE(uint16_t, a, v)
#define MIPS_STORE_U32(a, v) MIPS_STORE(uint32_t, a, v)
#define MIPS_STORE_U64(a, v) MIPS_STORE(uint64_t, a, v)
#define MIPS_STORE_U128(a, v) (::nue::legacy::mips::store128<MIPS_MEMORY>(ctx, base, (a), (v)))
#define MIPS_RAM_LOAD_U8(a) MIPS_RAM_LOAD(uint8_t, a)
#define MIPS_RAM_LOAD_U16(a) MIPS_RAM_LOAD(uint16_t, a)
#define MIPS_RAM_LOAD_U32(a) MIPS_RAM_LOAD(uint32_t, a)
#define MIPS_RAM_LOAD_U64(a) MIPS_RAM_LOAD(uint64_t, a)
#define MIPS_RAM_LOAD_U128(a) (::nue::legacy::mips::load_memory128<MIPS_MEMORY>(base, (a)))
#define MIPS_RAM_STORE_U8(a, v) MIPS_RAM_STORE(uint8_t, a, v)
#define MIPS_RAM_STORE_U16(a, v) MIPS_RAM_STORE(uint16_t, a, v)
#define MIPS_RAM_STORE_U32(a, v) MIPS_RAM_STORE(uint32_t, a, v)
#define MIPS_RAM_STORE_U64(a, v) MIPS_RAM_STORE(uint64_t, a, v)
#define MIPS_RAM_STORE_U128(a, v) (::nue::legacy::mips::store_memory128<MIPS_MEMORY>(base, (a), (v)))

// ---- exceptions and coprocessor 0. `next` is the address after the instruction (after the branch when it sat in a delay slot)
#define MIPS_SYSCALL(at, code, next) { ctx.pc = uint32_t(next); MIPS_HOST(ctx.host->syscall(ctx, base, uint32_t(at), uint32_t(code))) MIPS_EXPECT(next) }
#define MIPS_BREAK(at, code, next) { ctx.pc = uint32_t(next); MIPS_HOST(ctx.host->breakpoint(ctx, base, uint32_t(at), uint32_t(code))) MIPS_EXPECT(next) }
#define MIPS_TRAP(at, next) { ctx.pc = uint32_t(next); MIPS_HOST(ctx.host->trap(ctx, base, uint32_t(at))) MIPS_EXPECT(next) }
#define MIPS_OVERFLOW(at, next) { ctx.pc = uint32_t(next); MIPS_HOST(ctx.host->overflow(ctx, base, uint32_t(at))) MIPS_EXPECT(next) }
#define MIPS_COP0_READ(reg) (ctx.host->cop0_read(ctx, (reg)))
#define MIPS_COP0_WRITE(reg, value) (ctx.host->cop0_write(ctx, (reg), (value)))
#define MIPS_COP0_CONDITION() ((ctx.host->cop0_read(ctx, 32) & 1) != 0)      // bc0f, bc0t: the condition line of coprocessor 0 (on the PlayStation 2, whether the chosen DMA channels are done). Read as register 32
#define MIPS_COP0(at, word, next) { ctx.pc = uint32_t(next); MIPS_HOST(ctx.host->cop0(ctx, base, uint32_t(at), uint32_t(word))) MIPS_EXPECT(next) }

// ---- the geometry engine (r3000a). nue_legacy/ps1/bridge/recomp.h binds them to nue_legacy/ps1/gte/gte.hpp; without it the bridge gets everything
#ifndef MIPS_GTE_COMMAND
#define MIPS_GTE_COMMAND(at, word) (ctx.host->cop2(ctx, base, uint32_t(at), Host<MIPS_CONTEXT>::Cop2::command, 0, uint32_t(word)))
#define MIPS_GTE_READ_DATA(reg) (ctx.cop2_data[reg])
#define MIPS_GTE_WRITE_DATA(reg, value) (ctx.cop2_data[reg] = (value))
#define MIPS_GTE_READ_CONTROL(reg) (ctx.cop2_control[reg])
#define MIPS_GTE_WRITE_CONTROL(reg, value) (ctx.cop2_control[reg] = (value))
#endif

// ---- the PlayStation 2's vector unit 0, where macro mode needs the unit itself (r5900)
#define MIPS_VU0_START(at, address) (ctx.host->cop2(ctx, base, uint32_t(at), Host<MIPS_CONTEXT>::Cop2::start_program, 0, uint32_t(address)))
#define MIPS_VU0_WAIT(at) (ctx.host->cop2(ctx, base, uint32_t(at), Host<MIPS_CONTEXT>::Cop2::wait, 0, 0))
#define MIPS_VU0_WRITE_CONTROL(at, reg, value) (ctx.host->cop2(ctx, base, uint32_t(at), Host<MIPS_CONTEXT>::Cop2::write_control, (reg), (value)))
#define MIPS_VU0_READ_CONTROL(at, reg) (uint32_t(ctx.host->cop2(ctx, base, uint32_t(at), Host<MIPS_CONTEXT>::Cop2::read_control, (reg), 0)))

// ---- addresses inside sections that can be loaded anywhere: `placed` is the array of the module's section addresses
#define MIPS_SECTION_ADDRESS(placed, section, offset) ((placed)[section] + uint32_t(offset))
#define MIPS_HIGH16(address) ((uint32_t(address) + 0x8000u) >> 16)           // for a lui whose low half is added with its sign
#define MIPS_LOW16(address) (uint32_t(int32_t(int16_t(uint32_t(address)))))

// ---- what could not be translated: in the output only with allow_unresolved
#ifndef MIPS_UNIMPLEMENTED
#define MIPS_UNIMPLEMENTED(at, what) (ctx.host->unimplemented(ctx, uint32_t(at), (what)))
#endif
// A jump table's target that is none of the table's entries: the guest's own check excludes it.
#ifndef MIPS_SWITCH_MISS
#define MIPS_SWITCH_MISS(at, target) { ctx.pc = (target); ctx.host->unimplemented(ctx, uint32_t(at), "a jump table entry outside its table"); return; }
#endif
#ifndef MIPS_SYNC
#define MIPS_SYNC() (__atomic_signal_fence(__ATOMIC_SEQ_CST))
#endif
