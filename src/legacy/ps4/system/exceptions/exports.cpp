// system/exceptions: signals, which on this console a garbage collector uses to stop the other threads (sceKernelRaiseException). README.md says when a handler runs here.
#include "module.hpp"
#include "exceptions/functions.hpp"
#include "exceptions/state.hpp"

#include <cstddef>

namespace nue::legacy::ps4::system {
namespace {

using namespace exceptions;

#define NAMED(name, function) NUE_PS4_EXPORT_AS(name, function, Done, "")
#define NOTED(name, function, note) NUE_PS4_EXPORT_AS(name, function, Done, note)

constexpr const char kNextCall[] = "the handler runs at the next call of the thread that waits or may wait";
constexpr const char kProcessors[] = "errors of the processor stop the program and do not come here";

const Export kInstall[] = {NUE_PS4_EXPORT_NOTE(sceKernelInstallExceptionHandler, kProcessors), NUE_PS4_EXPORT(sceKernelRemoveExceptionHandler)};
const Export kRaise[] = {NUE_PS4_EXPORT_NOTE(sceKernelRaiseException, kNextCall)};

const Export kSmall[] = {                                                   // those that libkernel_psmkit has too
    NOTED("sigaction", set_action, kProcessors), NOTED("signal", set_handler, kProcessors), NAMED("sigemptyset", empty_set), NAMED("sigfillset", fill_set), NAMED("sigaddset", add_to_set),
    NAMED("sigdelset", remove_from_set), NAMED("sigismember", is_in_set), NAMED("sigprocmask", set_mask), NOTED("pthread_kill", kill_thread, kNextCall), NAMED("sigaltstack", set_signal_stack),
};
const Export kPosix[] = {
    NAMED("pthread_sigmask", set_thread_mask), NAMED("sigpending", pending_signals), NAMED("sigsuspend", suspend_until_signal), NAMED("sigwait", wait_for_signal),
    NAMED("sigwaitinfo", wait_for_information), NAMED("sigtimedwait", wait_with_limit), NAMED("siginterrupt", set_interrupts), NAMED("raise", raise_here),
    NOTED("kill", kill_process, kNextCall), NOTED("sigqueue", queue_signal, kNextCall),
};
const Export kKernel[] = {
    NAMED("_sigaction", set_action), NAMED("_sigprocmask", set_mask), NAMED("_sigsuspend", suspend_until_signal), NAMED("sigblock", block_old), NAMED("sigsetmask", set_mask_old),
    NUE_PS4_EXPORT_AS("_is_signal_return", is_signal_return, Done, "no frame is the kernel's"), NUE_PS4_DATA("_sigintr", g_interrupting),
    NUE_PS4_MISSING("sigreturn"), NUE_PS4_MISSING("sigvec"), NUE_PS4_MISSING("getcontext"), NUE_PS4_MISSING("setcontext"), NUE_PS4_MISSING("makecontext"), NUE_PS4_MISSING("swapcontext"),
};

template <size_t N> void add(const char* library, const Export (&table)[N]) { add_library(library, "libkernel", table, N); }

}  // namespace

void add_exceptions(Services&) {
    for (const char* library : {"libkernel", "libkernel_unity", "libkernel_exception"}) add(library, kInstall);
    for (const char* library : {"libkernel", "libkernel_unity"}) add(library, kRaise);
    for (const char* library : {"libkernel", "libScePosix", "libkernel_psmkit"}) add(library, kSmall);
    for (const char* library : {"libkernel", "libScePosix"}) add(library, kPosix);
    add("libkernel", kKernel);
    set_signal_delivery([](Pthread& thread, uint32_t) { deliver_pending(thread); });
}

}  // namespace nue::legacy::ps4::system
