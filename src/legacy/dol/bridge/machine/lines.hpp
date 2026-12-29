// The interrupt lines of the processor interface. A line may be set from any thread; what is lowered and raised before the guest looks is lost, as on the console.
#pragma once
#include "nue_legacy/dol/bridge/bus.hpp"

#include <atomic>

namespace nue::legacy::dol::bridge {

class GuestImpl;

class Lines final : public InterruptLines {
public:
    explicit Lines(GuestImpl& guest) : guest_(guest) {}
    void set(Interrupt line, bool level) override;
    void set_mask(uint32_t mask);
    uint32_t cause() const { return cause_.load(std::memory_order_acquire); }
    uint32_t pending() const { return cause() & mask_.load(std::memory_order_acquire); }
private:
    GuestImpl& guest_;
    std::atomic<uint32_t> cause_{0}, mask_{0};
};

}  // namespace nue::legacy::dol::bridge
