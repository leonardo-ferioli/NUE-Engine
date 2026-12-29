// The ports: registers behind which the packet memory passes by, at a page that has a register of its own.
#include "broadband/chip.hpp"

namespace nue::legacy::gamecube::bba {

uint8_t Chip::read_through(uint32_t pointer, uint32_t& offset) {
    const uint8_t value = memory(page(pointer), offset);
    if (++offset == kPage) {
        offset = 0;
        if (!(regs_[kGca] & kAutoPub)) set(pointer, pointer == kRrp ? next_receive_page(page(pointer)) : page(pointer) + 1);
    }
    return value;
}

void Chip::write_through(uint8_t value) {
    memory(page(kTwp), write_offset_) = value;
    if (++write_offset_ == kPage) {
        write_offset_ = 0;
        const uint32_t after = page(kTwp) + 1;
        if (!(regs_[kGca] & kAutoPub)) set(kTwp, after == page(kBp) ? page(kTlbp) : after);
    }
}

}  // namespace nue::legacy::gamecube::bba
