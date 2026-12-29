// The one header the output of nue_spu_recomp includes. A line of generated code uses the helpers of ops.h (spu_a(ra, rb), spu_shufb(ra, rb, rc) ...) and what is here.
// Compile it with clang and -fno-strict-aliasing -ffp-contract=off.
//
// A generated function keeps the registers it uses in locals and gives them back to the context wherever control may leave it, so that a function can end at any of these places
// and be entered there again. It leaves when the thread ends, when an interrupt is taken, and when code in the local store has changed: it is a translation of what lay there.
#pragma once
#include "nue_legacy/cell_spu/runtime.hpp"
#include "nue_legacy/cell_spu/ops.h"
#include "nue_legacy/cell_spu/ops/control.h"

#define SPU_FUNC(name) void name([[maybe_unused]] ::nue::legacy::cell_spu::SPUContext& ctx, [[maybe_unused]] uint8_t* ls)

namespace nue::legacy::cell_spu {

// ---- When a function has to return.
// ctx.image_changed counts writes to code. A function that began with SPU_ENTER() knows the count of that moment and notices any later one, also one that another thread made
// while it computed. Without SPU_ENTER() (`spu_seen` is the constant here), only what happens during a channel counts.
struct SPUNotSeen {};
inline constexpr SPUNotSeen spu_seen{};
#define SPU_ENTER() [[maybe_unused]] const uint32_t spu_seen = __atomic_load_n(&ctx.image_changed, __ATOMIC_ACQUIRE)

inline uint32_t spu_changes(const SPUContext&, uint32_t seen) { return seen; }
inline uint32_t spu_changes(const SPUContext& ctx, SPUNotSeen) { return __atomic_load_n(&ctx.image_changed, __ATOMIC_RELAXED); }

[[gnu::noinline, gnu::cold]] inline bool spu_must_leave(SPUContext& ctx, uint32_t seen) {
    if (__atomic_load_n(&ctx.leave, __ATOMIC_ACQUIRE) || __atomic_load_n(&ctx.image_changed, __ATOMIC_ACQUIRE) != seen) return true;
    return spu_take_interrupt(ctx);
}
// Between two instructions, with ctx.pc at the next one. True: return at once. ctx.pc says where to go on; it is 0 when an interrupt was taken.
// The other thread that ends a program, writes to its code or to a word it waits for does so at any time, so everything is read anew here.
inline bool spu_look_up(SPUContext& ctx, uint32_t seen) {
    __atomic_signal_fence(__ATOMIC_ACQ_REL);
    const uint32_t odd = ctx.interrupts | __atomic_load_n(&ctx.leave, __ATOMIC_RELAXED) | (__atomic_load_n(&ctx.image_changed, __ATOMIC_RELAXED) ^ seen);
    return odd && spu_must_leave(ctx, seen);
}
inline bool spu_look_up(SPUContext& ctx, SPUNotSeen) { return spu_look_up(ctx, spu_changes(ctx, spu_seen)); }

// ---- Calls through a register, and calls that go very deep.
// The function of the running image for ctx.pc. null: the image has none there, and run() goes on.
inline SPUFunc* spu_function_here(const SPUContext& ctx) {
    const SPUImage* const image = ctx.image;
    if (!image) return nullptr;
    const uint32_t address = image->relocatable ? ctx.pc - ctx.base : ctx.pc;
    const SPUFuncMapping* first = image->functions;
    for (uint32_t count = image->function_count; count; ) {
        const uint32_t half = count / 2;
        if (first[half].address < address) first += half + 1, count -= half + 1;
        else count = half;
    }
    return first != image->functions + image->function_count && first->address == address ? first->host : nullptr;
}
// Functions that call one another and never come back cost nothing on an SPU, and the host's stack here. When it has given this much, the call goes by way of run(), which
// begins again with an empty one. Too early is slower and not wrong: a host may move a thread to another stack.
inline constexpr uintptr_t kSpuMostStack = 192 * 1024;
inline bool spu_too_deep() {
    static thread_local uintptr_t top = 0;
    const uintptr_t here = reinterpret_cast<uintptr_t>(__builtin_frame_address(0));
    if (here > top) top = here;
    return top - here > kSpuMostStack;
}

// ---- What the SPU does when nothing goes on.
inline void spu_halted(SPUContext& ctx) { if (!__atomic_load_n(&ctx.leave, __ATOMIC_ACQUIRE)) ctx.leave = kHalted; }           // also when the host has nothing to say
[[gnu::noinline, gnu::cold]] inline void spu_illegal(SPUContext& ctx, uint32_t address, uint32_t word) {
    ctx.pc = address & kCodeMask;
    ctx.host->illegal(ctx, ctx.pc, word);
    spu_halted(ctx);
}
// A branch to itself. The program waits for good: somebody ends it, an interrupt takes it away, or its code changes.
template <class Seen> [[gnu::noinline, gnu::cold]] inline void spu_wait_for_good(SPUContext& ctx, Seen seen) {
    const uint32_t before = spu_changes(ctx, seen);
    while (!spu_look_up(ctx, before)) {
#if defined(__x86_64__) || defined(_M_X64)
        __builtin_ia32_pause();
#else
        __asm__ __volatile__("yield");
#endif
    }
}

}  // namespace nue::legacy::cell_spu

// Leaves the function; run() goes on at `to`.
#define SPU_GO(to) do { ctx.pc = (to) & ::nue::legacy::cell_spu::kCodeMask; return; } while (0)
// A jump to a place of another function. The host's stack does not grow.
#define SPU_TAIL(function, to) do { ctx.pc = (to) & ::nue::legacy::cell_spu::kCodeMask; if (spu_look_up(ctx, spu_seen)) [[unlikely]] return; [[clang::musttail]] return function(ctx, ls); } while (0)
// A guest call, with ctx.pc at its target: straight to the function, and out when it did not come back to the instruction after it. _DEEP: the function may call itself in the end.
#define SPU_CALL(function, next) do { if (spu_look_up(ctx, spu_seen)) [[unlikely]] return; function(ctx, ls); \
    if (ctx.pc != ((next) & ::nue::legacy::cell_spu::kCodeMask) || spu_look_up(ctx, spu_seen)) [[unlikely]] return; } while (0)
#define SPU_CALL_DEEP(function, next) do { if (spu_too_deep()) [[unlikely]] return; SPU_CALL(function, next); } while (0)
// A guest call through a register, with ctx.pc at its target.
#define SPU_CALL_INDIRECT(next) do { ::nue::legacy::cell_spu::SPUFunc* const there = spu_function_here(ctx); if (!there) return; SPU_CALL_DEEP(there, next); } while (0)
// Before a branch backward, and before one that allowed interrupts. The rest of the arguments gives the registers back.
#define SPU_LOOP(to, ...) do { ctx.pc = (to) & ::nue::legacy::cell_spu::kCodeMask; if (spu_look_up(ctx, spu_seen)) [[unlikely]] { __VA_ARGS__; return; } } while (0)
#define SPU_WAIT_FOR_GOOD(at) do { ctx.pc = (at) & ::nue::legacy::cell_spu::kCodeMask; spu_wait_for_good(ctx, spu_seen); return; } while (0)
// Channels, stop and asserts. The host may end the thread, or have put new code into the local store.
#define SPU_RDCH(rt, channel, next) do { const uint32_t before = spu_changes(ctx, spu_seen); ctx.pc = (next) & ::nue::legacy::cell_spu::kCodeMask; \
    spu_preferred(rt, spu_read_channel(ctx, channel)); if (spu_look_up(ctx, before)) [[unlikely]] return; } while (0)
#define SPU_RCHCNT(rt, channel) spu_preferred(rt, spu_count_channel(ctx, channel))
#define SPU_WRCH(channel, value, next) do { const uint32_t before = spu_changes(ctx, spu_seen); ctx.pc = (next) & ::nue::legacy::cell_spu::kCodeMask; \
    spu_write_channel(ctx, channel, value); if (spu_look_up(ctx, before)) [[unlikely]] return; } while (0)
#define SPU_STOP(code, next) do { ctx.pc = (next) & ::nue::legacy::cell_spu::kCodeMask; ctx.host->stop(ctx, code); return; } while (0)
#define SPU_HALT(next) do { ctx.pc = (next) & ::nue::legacy::cell_spu::kCodeMask; ctx.host->halt(ctx); spu_halted(ctx); return; } while (0)
#define SPU_ILLEGAL(address, word) do { spu_illegal(ctx, address, word); return; } while (0)
// sync: the program has changed its own code, and does not say where. dsync: what others wrote to the local store, and what this program did, keep their order.
#define SPU_SYNC(next) do { ctx.pc = (next) & ::nue::legacy::cell_spu::kCodeMask; __atomic_thread_fence(__ATOMIC_ACQ_REL); code_written(ctx, 0, ::nue::legacy::cell_spu::kLocalStore); return; } while (0)
#define SPU_DSYNC() __atomic_thread_fence(__ATOMIC_ACQ_REL)
// ctx.pc is a place this function does not have. The image's table does not lead here; one instruction by the interpreter, and run() looks again.
#define SPU_ELSEWHERE() do { ::nue::legacy::cell_spu::interpret(ctx, 1); return; } while (0)
