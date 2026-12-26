// The hooks of a machine that has nothing around the processor: every one stops with a message, except a trap, which goes on, and the reservation, which is a
// compare and swap.
#include "nue/core.h"
#include "nue_legacy/ppc/guest.hpp"
#include "nue_legacy/ppc/memory.h"

#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>

namespace nue::legacy::ppc {
namespace {
std::atomic<FatalHandler> g_fatal{nullptr};

template <class C> struct Defaults {
    static void syscall(C& c, uint8_t*) { fatal("ppc: a system call (r0 %08x, r11 %08x) and nobody to answer it", c.r0.u32, c.r11.u32); }
    static uint64_t timebase(C&) { fatal("ppc: the guest reads the time base, and the bridge gave no clock"); }
    static uint64_t load(C& c, uint8_t*, uint32_t a, uint32_t n) { fatal("ppc: a load of %u bytes at %08x, which is no memory (LR %08x)", n, a, uint32_t(c.lr)); }
    static void store(C& c, uint8_t*, uint32_t a, uint64_t v, uint32_t n) {
        fatal("ppc: a store of %u bytes (%llx) at %08x, which is no memory (LR %08x)", n, static_cast<unsigned long long>(v), a, uint32_t(c.lr));
    }
    static uint32_t mfspr(C&, uint32_t n) { fatal("ppc: the guest reads SPR %u, which nobody answers", n); }
    static void mtspr(C&, uint32_t n, uint32_t v) { fatal("ppc: the guest writes %08x to SPR %u, which nobody takes", v, n); }
    static void msr_changed(C&, uint8_t*, uint32_t) {}
    static void rfi(C&, uint8_t*) { fatal("ppc: rfi, and no exception to return from"); }
    static void poll(C& c, uint8_t*) { c.downcount = 1 << 20; }
    static void enter(C& c, uint8_t*, uint32_t) { c.attention = 0; }
    static bool store_conditional(C& c, uint8_t* base, uint32_t a, uint64_t v, uint32_t n) {
        return n == 8 ? ppc_swap_reserved<uint64_t>(c, base, a, v) : ppc_swap_reserved<uint32_t>(c, base, a, uint32_t(v));
    }
    static void trap(C&, uint32_t) {}
    static void pipe_full(C&, uint8_t*) { fatal("ppc: a store to the write-gather pipe, and nothing behind it"); }
    static void stop(C& c, PPCStop why, uint32_t a, const char* what) { fatal("ppc: %s %08x%s%s (LR %08x)", stop_name(why), a, what && *what ? ": " : "", what ? what : "", uint32_t(c.lr)); }
    static constexpr PPCHooks<C> kHooks = {&syscall, &timebase, &load, &store, &mfspr, &mtspr, &msr_changed, &rfi, &poll, &enter, &store_conditional, &trap, &pipe_full, &stop};
};
}  // namespace

template <> const PPCHooks<PPCContextCell>& PPCHooks<PPCContextCell>::defaults() { return Defaults<PPCContextCell>::kHooks; }
template <> const PPCHooks<PPCContext750>& PPCHooks<PPCContext750>::defaults() { return Defaults<PPCContext750>::kHooks; }

void ppc_miss_cell(PPCContextCell& ctx, uint8_t*) { ctx.hooks->stop(ctx, PPCStop::IndirectMiss, ctx.target, ""); }
void ppc_miss_750(PPCContext750& ctx, uint8_t*) { ctx.hooks->stop(ctx, PPCStop::IndirectMiss, ctx.target, ""); }

const char* stop_name(PPCStop why) {
    switch (why) {
        case PPCStop::IndirectMiss: return "a call to an address without a function,";
        case PPCStop::UnresolvedBranch: return "a branch the recompiler could not follow, at";
        case PPCStop::Unimplemented: return "an instruction the recompiler does not translate, at";
        case PPCStop::SwitchMiss: return "an index outside the jump table at";
        case PPCStop::BadReturn: return "a function that returns to another place than its caller, at";
    }
    return "a stop at";
}

void set_fatal_handler(FatalHandler handler) { g_fatal.store(handler); }
void fatal(const char* format, ...) {
    char text[1024];
    va_list list;
    va_start(list, format);
    std::vsnprintf(text, sizeof text, format, list);
    va_end(list);
    nue_log_write(NUE_LOG_FATAL, "ppc", nullptr, 0, "%s", text);
    nue_log_flush();
    std::fprintf(stderr, "%s\n", text);
    std::fflush(stderr);
    if (const FatalHandler handler = g_fatal.load()) handler(text);
    std::abort();
}

}  // namespace nue::legacy::ppc
