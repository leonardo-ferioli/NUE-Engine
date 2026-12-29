#include "host_functions.hpp"

namespace nue::legacy::arm::a64_run {

void HostFunctions::put(Slots& t, uint64_t address, A64Function function) {
    uint64_t i = address * kSpread >> t.shift;
    while (t.at[i].address.load(std::memory_order_relaxed)) i = (i + 1) & t.mask;
    t.at[i].function.store(function, std::memory_order_release);
    t.at[i].address.store(address, std::memory_order_release);              // last: who finds the address finds the function
}
// Twice as many slots as before, without the addresses that lost their function.
void HostFunctions::grow() {
    const uint32_t bits = all_.empty() ? 8 : 64 - all_.back()->shift + 1;
    auto next = std::make_unique<Slots>(Slots{64 - bits, (uint64_t(1) << bits) - 1, std::make_unique<Slot[]>(size_t(1) << bits)});
    used_ = 0;
    if (!all_.empty()) {
        const Slots& last = *all_.back();
        for (uint64_t i = 0; i <= last.mask; ++i)
            if (const A64Function f = last.at[i].function.load(std::memory_order_relaxed)) { put(*next, last.at[i].address.load(std::memory_order_relaxed), f); ++used_; }
    }
    slots_.store(next.get(), std::memory_order_release);
    all_.push_back(std::move(next));
}
void HostFunctions::set(uint64_t address, A64Function function) {
    Slots& t = *all_.back();
    for (uint64_t i = address * kSpread >> t.shift;; i = (i + 1) & t.mask) {
        const uint64_t there = t.at[i].address.load(std::memory_order_relaxed);
        if (there == address) return t.at[i].function.store(function, std::memory_order_release);
        if (!there) break;
    }
    if (!function) return;
    if (2 * (used_ + 1) > t.mask) grow();                                   // half of them stay free
    put(*all_.back(), address, function);
    ++used_;
}
bool HostFunctions::any(uint64_t from, uint64_t bytes) const {
    const Slots& t = *all_.back();
    for (uint64_t i = 0; i <= t.mask; ++i)
        if (t.at[i].function.load(std::memory_order_relaxed) && t.at[i].address.load(std::memory_order_relaxed) - from < bytes) return true;
    return false;
}

}  // namespace nue::legacy::arm::a64_run
