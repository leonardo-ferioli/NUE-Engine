#include "hal/shutdown.hpp"
#include "ex/lists.hpp"
#include "hal/hal.hpp"
#include "xe/xe.hpp"

namespace nue::legacy::xbox::system::hal {
namespace {
constexpr uint32_t kLink = offsetof(ShutdownRegistration, Link);

struct Shutdown {
    uint32_t list = 0;                                      // the head, in guest memory because the entries are
    bool pending = false;
};
uint32_t head(Kernel& k) {
    Shutdown& s = k.state<Shutdown>();
    if (!s.list) make_empty(k, s.list = k.allocate(sizeof(ListEntry)));
    return s.list;
}

void HalRegisterShutdownNotification(X86Context& ctx, Guest<ShutdownRegistration> registration, uint8_t add) {
    Kernel& k = Kernel::of(ctx);
    const uint32_t list = head(k), link = registration.address + kLink;
    const auto next = [&](uint32_t entry) { return k.ptr<ListEntry>(entry)->Flink; };
    uint32_t at = next(list);
    if (add) {
        const int32_t priority = k.ptr(registration)->Priority;
        while (at != list && k.ptr<ShutdownRegistration>(at - kLink)->Priority >= priority) at = next(at);     // behind those of the same priority
        insert_before(k, at, link);
        return;
    }
    while (at != list && at != link) at = next(at);
    if (at == link) remove_entry(k, link);
}

void HalReturnToFirmware(X86Context& ctx, uint32_t reason) { leave(ctx, Reason(reason), reason != kHalt && reason != kFatalErrorReboot); }
void HalInitiateShutdown(X86Context& ctx) { leave(ctx, kHalt, true); }
uint8_t HalIsResetOrShutdownPending(X86Context& ctx) { return Kernel::of(ctx).state<Shutdown>().pending; }
}  // namespace

void leave(X86Context& ctx, Reason reason, bool notify) {
    Kernel& k = Kernel::of(ctx);
    Shutdown& s = k.state<Shutdown>();
    const bool first = !s.pending;                          // a routine that leaves by itself does not start this again
    s.pending = true;
    if (first && notify) {
        for (const uint32_t list = head(k); !is_empty(k, list);) {
            const uint32_t link = k.ptr<ListEntry>(list)->Flink, registration = link - kLink;
            remove_entry(k, link);
            x86::call_guest(ctx, k.ptr<ShutdownRegistration>(registration)->Routine, {registration});
        }
    }
    const std::string launch = reason == kQuickReboot ? xe::hand_over_launch_data(k) : std::string();
    if (k.config.on_exit) k.config.on_exit(reason, launch);
    k.processor().end_run(0);
}

void add_shutdown(Exports& e) {
    NUE_XBOX_EXPORT(e, HalRegisterShutdownNotification);
    NUE_XBOX_EXPORT(e, HalReturnToFirmware);
    NUE_XBOX_EXPORT(e, HalInitiateShutdown);
    NUE_XBOX_EXPORT(e, HalIsResetOrShutdownPending);
}

}  // namespace nue::legacy::xbox::system::hal
