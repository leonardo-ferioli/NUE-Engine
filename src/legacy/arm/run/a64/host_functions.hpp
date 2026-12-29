// The functions that the host gives a guest, by address. Asking takes no lock; the A64Code sees to it that one thread at a time changes something.
#pragma once
#include "nue_legacy/arm/a64/context.h"

#include <atomic>
#include <memory>
#include <vector>

namespace nue::legacy::arm::a64_run {

class HostFunctions {
public:
    HostFunctions() { grow(); }
    A64Function at(uint64_t address) const {
        const Slots& t = *slots_.load(std::memory_order_acquire);
        for (uint64_t i = address * kSpread >> t.shift;; i = (i + 1) & t.mask) {
            const uint64_t there = t.at[i].address.load(std::memory_order_acquire);
            if (!there) return nullptr;                                     // there are always free ones
            if (there == address) return t.at[i].function.load(std::memory_order_acquire);
        }
    }
    void set(uint64_t address, A64Function function);                       // null: none any more. Not for address 0
    bool any(uint64_t from, uint64_t bytes) const;                          // one of them lies in this range
private:
    static constexpr uint64_t kSpread = 0x9E3779B97F4A7C15;
    struct Slot { std::atomic<uint64_t> address{0}; std::atomic<A64Function> function{nullptr}; };
    struct Slots { uint32_t shift; uint64_t mask; std::unique_ptr<Slot[]> at; };
    void grow();
    static void put(Slots& t, uint64_t address, A64Function function);

    std::atomic<const Slots*> slots_{nullptr};
    std::vector<std::unique_ptr<Slots>> all_;                               // the last one is in use. The others stay: somebody may be looking
    uint64_t used_ = 0;                                                     // slots of the last one with an address, also those without a function
};

}  // namespace nue::legacy::arm::a64_run
