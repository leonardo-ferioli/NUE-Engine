#include "sync/address_wait.hpp"

#include "nue_legacy/ps4/bridge/errors.hpp"

namespace nue::legacy::ps4::system::sync {

AddressPlace& place_of(const void* address) {
    static auto* const places = new AddressPlace[256];
    const uint64_t a = reinterpret_cast<uintptr_t>(address) >> 2;
    return places[(a * 0x9E3779B97F4A7C15u) >> 56];
}

uint32_t waiting_at(const AddressPlace& place, const void* address, At kind) {
    uint32_t n = 0;
    for (const Waiter* w = place.waiters.front(); w; w = w->next) {
        const auto& a = static_cast<const AddressWaiter&>(*w);
        n += a.address == address && a.kind == kind;
    }
    return n;
}
uint32_t wake_at(AddressPlace& place, const void* address, At kind, uint32_t most) {
    uint32_t n = 0;
    for (Waiter* w = place.waiters.front(); w && n < most;) {
        Waiter* const next = w->next;                                       // w may be gone as soon as it is awake
        const auto& a = static_cast<const AddressWaiter&>(*w);
        if (a.address == address && a.kind == kind) {
            place.waiters.remove(*w);
            wake(*w);
            ++n;
        }
        w = next;
    }
    return n;
}

int32_t wait_in(AddressPlace& place, AddressWaiter& w, int64_t deadline) {
    LeaveQueue leave(place.guard, place.waiters, w);
    for (;;) {
        const Parked how = park(w, deadline);
        if (how == Parked::Woken) return 0;
        if (how == Parked::TimedOut) return leave.now() ? kETIMEDOUT : 0;
        checkpoint(*w.thread);
    }
}

}  // namespace nue::legacy::ps4::system::sync
