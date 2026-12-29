// Signals from one thread to another, to itself, or to the process.
#include "exceptions/functions.hpp"
#include "exceptions/state.hpp"
#include "process/functions.hpp"
#include "threads/life.hpp"

namespace nue::legacy::ps4::system::exceptions {
namespace {

void send_now(Pthread& t, int32_t signal, const Arrival& arrival) {
    send(t, signal, arrival);
    if (&t == &self()) deliver_pending(t);                                  // to itself: the handler has run when the function returns
}
bool lets_through(Pthread& t, int32_t signal) {
    State& all = state();
    std::lock_guard lock(all.mutex);
    ThreadSignals& its = all.of(t);
    return !its.blocked.has(signal) || its.awaited.has(signal);
}
// Of a signal for the process: any thread that lets it through, the running one if it does.
Pthread& receiver(int32_t signal) {
    Pthread& mine = self();
    if (lets_through(mine, signal)) return mine;
    for (Pthread* const t : threads::everybody()) if (!t->finished && lets_through(*t, signal)) return *t;
    return mine;
}
int32_t to_process(int32_t process, int32_t signal, const Arrival& arrival) {
    if (signal != 0 && !SignalSet::possible(signal)) return posix_error(kEINVAL);
    if (process != process::kProcessId && process != 0 && process != -1) return posix_error(kESRCH);
    if (signal) send_now(receiver(signal), signal, arrival);
    return 0;
}

}  // namespace

int32_t sceKernelRaiseException(uint64_t thread, int32_t signal) {
    if (signal != kSigUser1) return kernel_error(kEINVAL);
    Pthread* const t = from_handle(thread);
    if (!t) return kernel_error(kESRCH);
    send_now(*t, signal, {kByThread, 0});
    return 0;
}
int32_t raise_here(int32_t signal) {
    if (signal != 0 && !SignalSet::possible(signal)) return posix_error(kEINVAL);
    if (signal) send_now(self(), signal, {kByThread, 0});
    return 0;
}
int32_t kill_process(int32_t process, int32_t signal) { return to_process(process, signal, {kByUser, 0}); }
int32_t queue_signal(int32_t process, int32_t signal, uint64_t value) { return to_process(process, signal, {kByQueue, value}); }
int32_t kill_thread(uint64_t thread, int32_t signal) {
    if (signal != 0 && !SignalSet::possible(signal)) return kEINVAL;
    Pthread* const t = from_handle(thread);
    if (!t) return kESRCH;
    if (signal) send_now(*t, signal, {kByThread, 0});
    return 0;
}

}  // namespace nue::legacy::ps4::system::exceptions
