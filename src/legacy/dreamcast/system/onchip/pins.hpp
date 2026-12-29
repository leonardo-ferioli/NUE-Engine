// Port A of the bus controller: sixteen pins of the processor that a program can read, or drive. Two of them tell which cable is plugged into the console's picture connector.
#pragma once

#include "part.hpp"

namespace nue::legacy::dreamcast::system::onchip {

class Pins final : public Block {
public:
    using Block::Block;
    uint32_t look(uint32_t address, bool taken) override;
    void write(uint32_t address, uint32_t value) override { registers()[address] = value; }            // what the pins that are outputs say
};

}  // namespace nue::legacy::dreamcast::system::onchip
