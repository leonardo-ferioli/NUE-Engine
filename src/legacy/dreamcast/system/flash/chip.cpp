// The chip as a device: reading it is reading bytes; writing one takes the three writes that open the chip and the command, and erasing takes five and the place. The boot ROM does that for programs; this is for one that
// does it itself. The chip's sectors are the partitions. It is ready at once: a program that waits for a byte to be written sees it the first time it looks.
#include "nue_legacy/dreamcast/system/flash.hpp"

#include "nue/core.h"

namespace nue::legacy::dreamcast::system {

namespace {
constexpr uint32_t kDoor = 0x7FF, kDoorOne = 0x555, kDoorTwo = 0x2AA;                           // 0x5555 and 0x2AAA; the chip looks at eleven bits
constexpr uint8_t kMaker = 0x04, kModel = 0x40;                                                 // Fujitsu, MBM29LV002TC
}  // namespace

uint64_t Flash::read(uint32_t address, unsigned bytes) {
    uint64_t value = 0;
    for (unsigned i = 0; i < bytes; ++i) {
        const uint32_t at = (address + i) & (kBytes - 1);
        uint8_t byte = bytes_[at];
        if (step_ == Step::identify) {
            const FlashPartition& factory = *partition(kFactory);
            switch (at & 3) {
                case 0: byte = kMaker; break;
                case 1: byte = kModel; break;
                case 2: byte = at >= factory.offset && at < factory.offset + factory.bytes; break;                 // is the sector protected
                default: byte = 0;
            }
        }
        value |= uint64_t(byte) << 8 * i;
    }
    return value;
}

void Flash::write(uint32_t address, uint64_t value, unsigned) {
    const uint32_t at = address & (kBytes - 1);
    const uint8_t v = uint8_t(value);
    const bool one = (at & kDoor) == kDoorOne, two = (at & kDoor) == kDoorTwo;
    const Step step = step_;
    step_ = Step::ready;
    bool understood = v == 0xF0 || v == 0xFF;                      // back to reading
    switch (step) {
        case Step::ready:
        case Step::identify:
            if (one && v == 0xAA) step_ = Step::first;
            break;
        case Step::first:
            if (two && v == 0x55) step_ = Step::second;
            break;
        case Step::second:
            if (!one) break;
            if (v == 0xA0) step_ = Step::program;
            else if (v == 0x80) step_ = Step::erase;
            else if (v == 0x90) step_ = Step::identify;
            break;
        case Step::program: understood = program(at, &v, 1); break;
        case Step::erase:
            if (one && v == 0xAA) step_ = Step::erase_first;
            break;
        case Step::erase_first:
            if (two && v == 0x55) step_ = Step::erase_second;
            break;
        case Step::erase_second:
            if (v == 0x30) {
                for (unsigned number = 0; number < kPartitions; ++number) {
                    const FlashPartition& p = *partition(number);
                    if (at - p.offset < p.bytes) understood = erase(p.offset);
                }
            } else if (one && v == 0x10) {
                for (unsigned number = kReserved; number < kPartitions; ++number) erase(partition(number)->offset);
                understood = true;
            }
            break;
    }
    if (step_ != Step::ready || understood || complained_) return;
    complained_ = true;
    nue_log_write(NUE_LOG_WARN, "dreamcast.system", nullptr, 0, "flash memory: %02X written to %05X is no command of the chip there, or the place is protected: it changes nothing", v, unsigned(at));
}

}  // namespace nue::legacy::dreamcast::system
