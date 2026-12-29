// Waiting for several sockets, with the same answers from every system.
#include "system/platform.hpp"

#include <algorithm>
#include <chrono>
#include <thread>

namespace nue::legacy::host_sockets {
namespace {
using Clock = std::chrono::steady_clock;
#if defined(_WIN32)
using Entry = WSAPOLLFD;
constexpr short kIn = POLLRDNORM, kOut = POLLWRNORM, kBand = POLLRDBAND;            // WSAPoll refuses POLLPRI
int ask(std::vector<Entry>& list, int wait) { return ::WSAPoll(list.data(), ULONG(list.size()), wait); }
#else
using Entry = pollfd;
constexpr short kIn = POLLIN, kOut = POLLOUT, kBand = POLLPRI;
int ask(std::vector<Entry>& list, int wait) { return ::poll(list.data(), nfds_t(list.size()), wait); }
#endif
// Where "hung up" says that both directions are closed. Windows and Apple say it as soon as the other side has finished sending.
#if defined(_WIN32) || defined(__APPLE__)
constexpr bool kHungUpBothWays = false;
#else
constexpr bool kHungUpBothWays = true;
#endif
constexpr int kStep = 20;                                   // milliseconds between two looks at a connection that WSAPoll may keep silent about

uint32_t translate(const Socket& s, uint32_t wanted, short r) {
    uint32_t ready = 0;
    if (r & (kIn | POLLHUP)) ready |= kRead;
    if (r & kOut) ready |= kWrite;
    if (r & kBand) ready |= kUrgent;
    if (r & POLLHUP && kHungUpBothWays) ready |= kWrite;
    if (r & (POLLERR | POLLNVAL)) ready |= kFailed;
    if (Inside::connecting(s)) {
#if defined(_WIN32)
        if (!r && host::connect_failed(host::Fd(s.native()))) r = POLLERR;
        if (r & POLLERR) ready |= kFailed;
#endif
        if (r & (kOut | POLLERR | POLLHUP)) ready |= kWrite;        // it ended, one way or the other
    }
    return ready & (wanted | kFailed);
}
void sleep(int64_t milliseconds) { if (milliseconds > 0) std::this_thread::sleep_for(std::chrono::milliseconds(milliseconds)); }
}  // namespace

size_t poll(std::span<Poll> entries, int32_t milliseconds) {
    static thread_local std::vector<Entry> list;
    static thread_local std::vector<size_t> which;
    list.clear();
    which.clear();
    size_t ready = 0;
    bool connecting = false;
    for (size_t i = 0; i < entries.size(); ++i) {
        Poll& p = entries[i];
        p.ready = 0;
        if (!p.socket || !p.socket->is_open()) { p.ready = kFailed; ++ready; continue; }
        if (Inside::idle(*p.socket)) continue;              // Linux calls it hung up, the others say nothing
        if (Inside::failed(*p.socket)) {                    // both directions have ended, and the error was taken; Windows goes on showing it
            p.ready = p.wanted & (kRead | kWrite);
            ready += p.ready != 0;
            continue;
        }
        Entry e{};
        e.fd = host::Fd(p.socket->native());
        e.events = short((p.wanted & kRead ? kIn : 0) | (p.wanted & kWrite ? kOut : 0) | (p.wanted & kUrgent ? kBand : 0));
        list.push_back(e);
        which.push_back(i);
        connecting |= Inside::connecting(*p.socket);
    }
    const bool endless = milliseconds < 0 && !ready;
    if (endless && list.empty()) return 0;
    const auto until = Clock::now() + std::chrono::milliseconds(ready ? 0 : std::max(milliseconds, 0));
    for (;;) {
        int64_t wait = endless ? -1 : std::max<int64_t>(0, std::chrono::ceil<std::chrono::milliseconds>(until - Clock::now()).count());
#if defined(_WIN32)
        if (connecting && (wait < 0 || wait > kStep)) wait = kStep;
#endif
        int said = 0;
        if (list.empty()) sleep(wait);
        else said = ask(list, int(wait));
        if (said < 0) {                                     // interrupted, or out of memory for a moment
            for (Entry& e : list) e.revents = 0;
            sleep(host::last_error() == Error::Interrupted ? 0 : 1);
        }
        for (size_t i = 0; i < list.size(); ++i) {
            Poll& p = entries[which[i]];
            p.ready = translate(*p.socket, p.wanted, list[i].revents);
            ready += p.ready != 0;
        }
        if (ready || (!endless && Clock::now() >= until)) return ready;
        if (said > 0) sleep(1);                             // the host has news that nobody here asked for, and would have them at once again
    }
}

}  // namespace nue::legacy::host_sockets
