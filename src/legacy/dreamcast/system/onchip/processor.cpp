#include "processor.hpp"

namespace nue::legacy::dreamcast::system::onchip {

namespace {
constexpr uint32_t kEmptyData = 1u << 3, kEmptyInstructions = 1u << 11;                                 // CCR.OCI, CCR.ICI: they do something, and read as 0
constexpr uint32_t kTranslate = 1u << 0, kForgetPages = 1u << 2;                                      // MMUCR.AT, MMUCR.TI
constexpr uint32_t kMainMemory = 0x0C000000;
}  // namespace

void Processor::write(uint32_t address, uint32_t value) {
    switch (address) {
        case kCcr:
            registers()[kCcr] = value & ~(kEmptyData | kEmptyInstructions);
            if (wiring_.cache_control) wiring_.cache_control(registers()[kCcr]);
            // There is no cache here. A program empties the one for instructions when it has written some, and does not say where.
            if (value & kEmptyInstructions) wiring_.bus.wrote_code(kMainMemory, kRamBytes);
            return;
        case kQacr0: case kQacr1:
            registers()[address] = value;
            if (wiring_.queue_target) wiring_.queue_target(address == kQacr1, value);
            return;
        case kMmucr:
            registers()[kMmucr] = value & ~kForgetPages;
            if (value & kTranslate) registers().refused(kMmucr, 0, "the program switches the translation of addresses on (MMU). There is none here: addresses mean what they mean without it");
            return;
        default: return;
    }
}

void Processor::reset() {
    if (wiring_.cache_control) wiring_.cache_control(registers()[kCcr]);
    if (wiring_.queue_target) for (unsigned queue = 0; queue < 2; ++queue) wiring_.queue_target(queue, registers()[queue ? kQacr1 : kQacr0]);
}

}  // namespace nue::legacy::dreamcast::system::onchip
