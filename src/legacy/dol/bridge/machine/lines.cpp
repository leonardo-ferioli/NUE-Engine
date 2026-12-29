#include "machine/lines.hpp"
#include "guest_impl.hpp"

namespace nue::legacy::dol::bridge {

void Lines::set(Interrupt line, bool level) {
    const uint32_t bit = 1u << uint32_t(line);
    if (!level) { cause_.fetch_and(~bit, std::memory_order_acq_rel); return; }
    const uint32_t before = cause_.fetch_or(bit, std::memory_order_acq_rel);
    if (!(before & bit) && (pending() & bit)) guest_.look_soon();
}

void Lines::set_mask(uint32_t mask) {
    mask_.store(mask, std::memory_order_release);
    if (pending()) guest_.look_soon();
}

}  // namespace nue::legacy::dol::bridge
