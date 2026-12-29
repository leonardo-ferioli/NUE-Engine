// CCN, the part that belongs to the processor itself: caches, store queues, address translation. TRA, EXPEVT and INTEVT are plain registers: the bridge and Interrupts write them, the program reads them (and may write).
#pragma once

#include "part.hpp"

namespace nue::legacy::dreamcast::system::onchip {

class Processor final : public Block {
public:
    using Block::Block;
    void write(uint32_t address, uint32_t value) override;
    void reset() override;
};

}  // namespace nue::legacy::dreamcast::system::onchip
