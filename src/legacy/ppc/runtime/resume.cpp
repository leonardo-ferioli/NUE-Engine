// The places of the host's stack that calls returning twice go back to (nue_legacy/ppc/resume.h), by the guest address each was saved under.
#include "nue_legacy/ppc/resume.h"
#include "nue_legacy/ppc/guest.hpp"

#include <memory>
#include <mutex>
#include <unordered_map>

namespace nue::legacy::ppc {
namespace {

template <class C> struct Save {
    std::jmp_buf place;
    const char* frame = nullptr;            // of the function that made the call
    uint32_t result = 0;
    C context;
};
template <class C> struct Saves {
    std::mutex mutex;
    std::unordered_map<uint32_t, std::unique_ptr<Save<C>>> by_address;
};
template <class C> Saves<C>& saves() { static Saves<C> s; return s; }
template <class C> thread_local Save<C>* t_resumed = nullptr;

template <class C> Save<C>* find(uint32_t address) {
    Saves<C>& all = saves<C>();
    std::lock_guard<std::mutex> lock(all.mutex);
    const auto s = all.by_address.find(address);
    return s == all.by_address.end() ? nullptr : s->second.get();
}
template <class C> void forget(uint32_t address) {
    Saves<C>& all = saves<C>();
    std::lock_guard<std::mutex> lock(all.mutex);
    all.by_address.erase(address);
}
// Saves of frames in [low, high): those functions have returned, or are about to be jumped over.
template <class C> void forget_frames(const char* low, const char* high) {
    Saves<C>& all = saves<C>();
    std::lock_guard<std::mutex> lock(all.mutex);
    std::erase_if(all.by_address, [&](const auto& s) { return s.second->frame >= low && s.second->frame < high; });
}

template <class C> std::jmp_buf& save(C& ctx, const void* frame) {
    Saves<C>& all = saves<C>();
    std::lock_guard<std::mutex> lock(all.mutex);
    std::unique_ptr<Save<C>>& s = all.by_address[ctx.r3.u32];
    if (!s) s = std::make_unique<Save<C>>();
    s->frame = static_cast<const char*>(frame);
    s->context = ctx;
    return s->place;
}

// What must be done before the jump, in a function of its own: nothing with a destructor may be alive where the jump starts.
template <class C> __attribute__((noinline)) Save<C>* prepare(uint32_t address, uint32_t result, const char* here) {
    Save<C>* s = find<C>(address);
    if (!s) fatal("ppc: the guest goes back to the context at %08x, which nobody saved, or whose function has returned", address);
    if (s->frame <= here) fatal("ppc: the guest goes back to the context at %08x, which was saved on another stack", address);
    forget_frames<C>(here, s->frame);
    s->result = result;
    t_resumed<C> = s;
    return s;
}
template <class C> [[noreturn]] void resume(uint32_t address, uint32_t result) {
    PPC_LONGJMP(prepare<C>(address, result, static_cast<const char*>(__builtin_frame_address(0)))->place, 1);
    __builtin_unreachable();
}

template <class C> void copy_registers(C& ctx, const C& from) {
    // functions, hooks, host, downcount and attention lie together, and are the machine's. Other threads write attention.
    constexpr size_t kFirst = offsetof(C, functions), kAfter = offsetof(C, attention) + sizeof(uint32_t);
    static_assert(kAfter == kFirst + 3 * sizeof(void*) + 2 * sizeof(uint32_t));
    auto* const to = reinterpret_cast<uint8_t*>(&ctx);
    const auto* const saved = reinterpret_cast<const uint8_t*>(&from);
    std::memcpy(to, saved, kFirst);
    std::memcpy(to + kAfter, saved + kAfter, sizeof(C) - kAfter);
    ctx.reserved_bytes = 0;
    PPCFPSCRRegister::setcsr(ctx.fpscr.csr);                                    // the jump leaves the host's rounding mode alone on some systems
}

}  // namespace

void ppc_resume(PPCContext750&, uint32_t address, uint32_t result) { resume<PPCContext750>(address, result); }
void ppc_resume(PPCContextCell&, uint32_t address, uint32_t result) { resume<PPCContextCell>(address, result); }
bool ppc_can_resume(uint32_t address) { return find<PPCContext750>(address) != nullptr; }
bool ppc_can_resume(const PPCContextCell&, uint32_t address) { return find<PPCContextCell>(address) != nullptr; }
PPCContext750* ppc_saved_context(uint32_t address) { Save<PPCContext750>* s = find<PPCContext750>(address); return s ? &s->context : nullptr; }
PPCContextCell* ppc_saved_context(const PPCContextCell&, uint32_t address) { Save<PPCContextCell>* s = find<PPCContextCell>(address); return s ? &s->context : nullptr; }
void ppc_forget(uint32_t address) { forget<PPCContext750>(address); }
void ppc_forget(const PPCContextCell&, uint32_t address) { forget<PPCContextCell>(address); }

std::jmp_buf& ppc_save(PPCContext750& ctx, const void* frame) { return save(ctx, frame); }
std::jmp_buf& ppc_save(PPCContextCell& ctx, const void* frame) { return save(ctx, frame); }
void ppc_resumed(PPCContext750& ctx) {
    const Save<PPCContext750>& s = *t_resumed<PPCContext750>;
    PPCPipe* const pipe = ctx.pipe;
    copy_registers(ctx, s.context);
    ctx.pipe = pipe;
    ctx.r3.u64 = s.result;
}
void ppc_resumed(PPCContextCell& ctx) {
    const Save<PPCContextCell>& s = *t_resumed<PPCContextCell>;
    copy_registers(ctx, s.context);
    ctx.r3.s64 = int32_t(s.result);
}
void ppc_leave(const PPCContext750&, const void* frame) { const auto* f = static_cast<const char*>(frame); forget_frames<PPCContext750>(f, f + 1); }
void ppc_leave(const PPCContextCell&, const void* frame) { const auto* f = static_cast<const char*>(frame); forget_frames<PPCContextCell>(f, f + 1); }

}  // namespace nue::legacy::ppc
