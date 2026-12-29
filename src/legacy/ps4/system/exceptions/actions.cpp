// Who handles what.
#include "exceptions/functions.hpp"
#include "exceptions/state.hpp"

namespace nue::legacy::ps4::system::exceptions {
namespace {

// The errors of the processor, and the one that threads send each other.
bool exception_of_console(int32_t s) { return s == kSigHup || s == kSigIll || s == kSigFpe || s == kSigBus || s == kSigSegv || s == kSigUser1; }
bool can_be_handled(int32_t s) { return SignalSet::possible(s) && s != kSigKill && s != kSigStop && s != kSigThread; }

}  // namespace

int32_t sceKernelInstallExceptionHandler(int32_t signal, uint64_t handler) {
    if (!exception_of_console(signal)) return kernel_error(kEINVAL);
    State& all = state();
    std::lock_guard lock(all.mutex);
    Handling& h = all.handlings[signal];
    if (h.console) return kernel_error(kEAGAIN);
    h = {};
    h.action.handler = handler;
    h.action.flags = kRestart | kWithInfo;
    h.console = handler != kDefault;
    return 0;
}
int32_t sceKernelRemoveExceptionHandler(int32_t signal) {
    if (!exception_of_console(signal)) return kernel_error(kEINVAL);
    State& all = state();
    std::lock_guard lock(all.mutex);
    all.handlings[signal] = {};
    return 0;
}

int32_t set_action(int32_t signal, const Action* fresh, Action* old) {
    if (!can_be_handled(signal)) return posix_error(kEINVAL);
    State& all = state();
    std::lock_guard lock(all.mutex);
    Handling& h = all.handlings[signal];
    const Action before = h.action;
    if (fresh) h = {*fresh, false};
    if (old) *old = before;
    return 0;
}
uint64_t set_handler(int32_t signal, uint64_t handler) {
    Action fresh, old;
    fresh.handler = handler;
    fresh.flags = kRestart;
    return set_action(signal, &fresh, &old) ? kFailed : old.handler;
}
int32_t set_interrupts(int32_t signal, int32_t interrupts) {
    if (!can_be_handled(signal)) return posix_error(kEINVAL);
    State& all = state();
    std::lock_guard lock(all.mutex);
    int32_t& flags = all.handlings[signal].action.flags;
    flags = interrupts ? flags & ~int32_t(kRestart) : flags | kRestart;
    return 0;
}

}  // namespace nue::legacy::ps4::system::exceptions
