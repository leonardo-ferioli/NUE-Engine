// Events, select and WSAPoll.
#include "winsock/api.hpp"

#include <algorithm>
#include <chrono>

namespace nue::legacy::xone::net {

uint64_t WSACreateEvent() {
    if (!ready()) return 0;
    const uint64_t h = kernel::open_handle(Ref<kernel::Event>::adopt(new kernel::Event(true, false)));
    if (!h) kernel::set_last_error(kNotEnoughMemory);
    return h;
}
static Ref<kernel::Event> event_of(uint64_t h) {
    if (!ready()) return {};
    return kernel::find<kernel::Event>(h, kernel::Kind::Event);
}
Bool WSACloseEvent(uint64_t h) { return event_of(h) && kernel::close_handle(h); }
Bool WSASetEvent(uint64_t h) { const auto e = event_of(h); if (e) kernel::set_event(*e); return bool(e); }
Bool WSAResetEvent(uint64_t h) { const auto e = event_of(h); if (e) kernel::reset_event(*e); return bool(e); }
uint32_t WSAWaitForMultipleEvents(uint32_t count, const uint64_t* events, Bool all, uint32_t milliseconds, Bool) {
    if (!ready()) return kernel::kWaitFailed;
    if (!count || count > 64) { kernel::set_last_error(kInvalidParameter); return kernel::kWaitFailed; }
    Ref<kernel::Waitable> objects[64];
    kernel::Waitable* list[64];
    for (uint32_t i = 0; i < count; ++i) {
        objects[i] = kernel::find_waitable(events[i]);
        if (!objects[i]) return kernel::kWaitFailed;
        list[i] = objects[i].get();
    }
    return kernel::wait(list, count, all != 0, milliseconds);
}

int32_t WSAEventSelect(uint64_t h, uint64_t event, int32_t which) {
    const auto s = socket_of(h);
    if (!s) return -1;
    Ref<kernel::Event> e;
    if (which) { e = kernel::find<kernel::Event>(event, kernel::Kind::Event); if (!e) return result(kInvalid); }
    return result(s->select_events(std::move(e), uint32_t(which)));
}
int32_t WSAEnumNetworkEvents(uint64_t h, uint64_t event, NetworkEvents* out) {
    const auto s = socket_of(h);
    if (!s) return -1;
    if (!out) return result(kFault);
    Ref<kernel::Event> e;
    if (event) { e = kernel::find<kernel::Event>(event, kernel::Kind::Event); if (!e) return result(kNotSocket); }
    return result(s->take_events(e.get(), *out));
}

namespace {
struct Asked { Ref<Socket> socket; uint32_t wanted, ready; };
// Until one of them is ready or the time has passed; returns how many are.
uint32_t wait_ready(std::vector<Asked>& list, int64_t microseconds) {
    using Clock = std::chrono::steady_clock;
    const auto deadline = Clock::now() + std::chrono::microseconds(std::max<int64_t>(microseconds, 0));
    const auto ask = [&] { uint32_t n = 0; for (Asked& a : list) { a.ready = a.socket ? a.socket->is_ready(a.wanted) : 0; n += a.ready != 0; } return n; };
    for (;;) {
        if (const uint32_t n = ask(); n || !microseconds) return n;
        kernel::Event event(true, false);
        std::vector<Waiter> waiters(list.size());
        for (size_t i = 0; i < list.size(); ++i) { waiters[i] = {list[i].wanted & ~uint32_t(host::kFailed), &event}; if (list[i].socket) list[i].socket->add_waiter(waiters[i]); }
        uint32_t ms = kernel::kInfinite;
        if (microseconds > 0) ms = uint32_t(std::clamp<int64_t>(std::chrono::ceil<std::chrono::milliseconds>(deadline - Clock::now()).count(), 0, 0x7FFFFFFF));
        kernel::Waitable* const one[] = {&event};
        const uint32_t r = kernel::wait(one, 1, false, ms);
        for (size_t i = 0; i < list.size(); ++i) if (list[i].socket) list[i].socket->remove_waiter(waiters[i]);
        if (r == kernel::kWaitTimeout) return ask();
    }
}
}  // namespace

int32_t WSAFDIsSet(uint64_t s, const FdSet* set) {
    if (set) for (uint32_t i = 0; i < std::min(set->count, 64u); ++i) if (set->sockets[i] == s) return 1;
    return 0;
}
int32_t select(int32_t, FdSet* read, FdSet* write, FdSet* except, const TimeValue* timeout) {
    if (!ready()) return -1;
    if ((!read || !read->count) && (!write || !write->count) && (!except || !except->count)) return result(kInvalid);
    std::vector<uint64_t> handles;                          // one entry per socket, whatever the sets it is in
    std::vector<Asked> list;
    const auto add = [&](const FdSet* set, uint32_t wanted) {
        if (set) for (uint32_t i = 0; i < std::min(set->count, 64u); ++i) {
            const auto it = std::find(handles.begin(), handles.end(), set->sockets[i]);
            if (it != handles.end()) { list[size_t(it - handles.begin())].wanted |= wanted; continue; }
            auto s = socket_of(set->sockets[i]);
            if (!s) return false;
            handles.push_back(set->sockets[i]);
            list.push_back({std::move(s), wanted, 0});
        }
        return true;
    };
    if (!add(read, host::kRead) || !add(write, host::kWrite) || !add(except, host::kUrgent | host::kFailed)) return -1;
    wait_ready(list, timeout ? int64_t(timeout->seconds) * 1000000 + timeout->microseconds : -1);
    int32_t total = 0;
    const auto keep = [&](FdSet* set, uint32_t wanted) {
        if (!set) return;
        uint32_t n = 0;
        for (uint32_t i = 0; i < std::min(set->count, 64u); ++i) {
            const uint64_t h = set->sockets[i];
            if (list[size_t(std::find(handles.begin(), handles.end(), h) - handles.begin())].ready & wanted) set->sockets[n++] = h;
        }
        set->count = n;
        total += int32_t(n);
    };
    keep(read, host::kRead);
    keep(write, host::kWrite);
    keep(except, host::kUrgent | host::kFailed);
    return total;
}

int32_t WSAPoll(PollEntry* entries, uint32_t count, int32_t milliseconds) {
    constexpr int16_t kIn = 0x0300, kInNormal = 0x0100, kInBand = 0x0200, kOut = 0x0010, kError = 1, kHungUp = 2, kInvalidSocket = 4;
    if (!ready()) return -1;
    if (!entries || !count) return result(kInvalid);
    std::vector<Asked> list(count);
    int32_t n = 0;
    for (uint32_t i = 0; i < count; ++i) {
        entries[i].happened = 0;
        if (int64_t(entries[i].socket) < 0) { entries[i].happened = kInvalidSocket; continue; }      // left out on purpose
        list[i].socket = socket_of(entries[i].socket);
        if (!list[i].socket) { entries[i].happened = kInvalidSocket; ++n; continue; }
        list[i].wanted = (entries[i].events & kInNormal ? uint32_t(host::kRead) : 0) | (entries[i].events & kOut ? uint32_t(host::kWrite) : 0) | (entries[i].events & kInBand ? uint32_t(host::kUrgent) : 0) | host::kFailed;
    }
    wait_ready(list, n ? 0 : milliseconds < 0 ? -1 : int64_t(milliseconds) * 1000);
    for (uint32_t i = 0; i < count; ++i) {
        const uint32_t r = list[i].ready;
        if (!r) continue;
        ++n;
        entries[i].happened = int16_t((r & host::kRead ? kInNormal : 0) | (r & host::kUrgent ? kInBand : 0) | (r & host::kWrite ? kOut : 0));
        if (r & host::kFailed) entries[i].happened = int16_t((entries[i].happened & kIn) | kError | kHungUp);
    }
    return n;
}

}  // namespace nue::legacy::xone::net
