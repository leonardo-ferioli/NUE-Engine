// CoreDispatcher: what has to happen on the thread of the title's window waits here until the title asks for it (ProcessEvents).
#include "winrt/app/app.hpp"

#include "nue/core.h"

namespace nue::legacy::xone::app {
namespace {
constexpr HResult kWrongThread = int32_t(0x8001010E);           // RPC_E_WRONG_THREAD
constexpr unsigned kInvoke = 3;

struct IIdleArguments;
class IdleArguments final : public RuntimeObject<IdleArguments, Interface<IIdleArguments>> {
public:
    static constexpr const char* kName = "Windows.UI.Core.IdleDispatchedHandlerArgs";
    static constexpr Guid kIids[] = {{0x98BB6A24, 0xDC1C, 0x43CB, {0xB4, 0xED, 0xD1, 0xC0, 0xEB, 0x23, 0x91, 0xF3}}};
    IdleArguments() { Interface<IIdleArguments>::vtable = vtable_named<Interface<IIdleArguments>, NUE_XONE_IINSPECTABLE(IdleArguments), &IdleArguments::get_IsDispatcherIdle>("IIdleDispatchedHandlerArgs"); }
    HResult get_IsDispatcherIdle(bool* out) { if (!out) return E_Pointer; *out = true; return S_Ok; }
};
}  // namespace

Dispatcher& dispatcher() { static auto* d = make<Dispatcher>(); return *d; }

Dispatcher::Dispatcher() {
    Interface<ICoreDispatcher>::vtable = vtable_named<Interface<ICoreDispatcher>, NUE_XONE_IINSPECTABLE(Dispatcher), &Dispatcher::get_HasThreadAccess, &Dispatcher::ProcessEvents, &Dispatcher::RunAsync, &Dispatcher::RunIdleAsync>("ICoreDispatcher");
    Interface<ICoreAcceleratorKeys>::vtable = vtable_named<Interface<ICoreAcceleratorKeys>, NUE_XONE_IINSPECTABLE(Dispatcher), &Dispatcher::add_AcceleratorKeyActivated, &Dispatcher::remove_AcceleratorKeyActivated>("ICoreAcceleratorKeys");
}
void Dispatcher::post(Work work, int32_t priority) {
    { std::lock_guard lock(mutex_); work_[priority >= High ? 0 : priority == Normal ? 1 : priority == Low ? 2 : 3].push_back(std::move(work)); }
    kernel::set_event(ready_);
}
void Dispatcher::quit() { { std::lock_guard lock(mutex_); quit_ = true; } kernel::set_event(ready_); }
bool Dispatcher::take(Work& out) {
    std::lock_guard lock(mutex_);
    for (auto& queue : work_) if (!queue.empty()) { out = std::move(queue.front()); queue.pop_front(); return true; }
    return false;
}

HResult Dispatcher::get_HasThreadAccess(bool* out) { if (!out) return E_Pointer; *out = here(); return S_Ok; }
HResult Dispatcher::ProcessEvents(X64Context& c, int32_t option) {
    if (!here()) return kWrongThread;
    if (option < OneAndAllPending || option > AllIfPresent) return E_InvalidArg;
    bool any = false;
    for (;;) {
        Work work;
        if (take(work)) {
            work(c);
            any = true;
            if (option == OneIfPresent) return S_Ok;
            continue;
        }
        if (option == OneIfPresent || option == AllIfPresent || (option == OneAndAllPending && any)) return S_Ok;
        { std::lock_guard lock(mutex_); if (quit_) return S_Ok; }
        kernel::Waitable* const one[] = {&ready_};
        kernel::wait(one, 1, false, kernel::kInfinite);
    }
}
HResult Dispatcher::queue(X64Context&, int32_t priority, void* handler, bool idle, void** out) {
    if (!out) return E_Pointer;
    *out = nullptr;
    if (!handler) return E_InvalidArg;
    Async* action = make<Async>(async_action());
    *out = action->guest();
    post([action, kept = GuestRef::share(action->guest()), run = GuestRef::share(handler), idle](X64Context& c) {
        int32_t status = 0;
        action->get_Status(&status);
        if (status == int32_t(Async::Status::Canceled)) return;
        const GuestRef arguments = GuestRef::take(idle ? make<IdleArguments>()->guest() : nullptr);
        const HResult r = idle ? call_method<HResult>(c, run.get(), kInvoke, arguments.get()) : call_method<HResult>(c, run.get(), kInvoke);
        if (r < 0) NUE_LOGW("xone", "something the title left for its window's thread answered %08x", unsigned(r));
        action->complete(c, r);
    }, priority);
    return S_Ok;
}
HResult Dispatcher::RunAsync(X64Context& c, int32_t priority, void* handler, void** out) { return queue(c, priority, handler, false, out); }
HResult Dispatcher::RunIdleAsync(X64Context& c, void* handler, void** out) { return queue(c, Idle, handler, true, out); }
HResult Dispatcher::add_AcceleratorKeyActivated(void* handler, int64_t* token) { return keys_.add(handler, token); }
HResult Dispatcher::remove_AcceleratorKeyActivated(int64_t token) { return keys_.remove(token); }
}  // namespace nue::legacy::xone::app
