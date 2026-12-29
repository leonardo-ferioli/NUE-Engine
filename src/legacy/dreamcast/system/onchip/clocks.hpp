// CPG: which clock runs how fast, and which parts of the chip stand still to save power. The console runs at 200, 100 and 50 MHz, and nobody changes it; what a program writes is kept and, when it means something else, said.
#pragma once

#include "part.hpp"

namespace nue::legacy::dreamcast::system::onchip {

class Clocks final : public Block {
public:
    using Block::Block;
    void write(uint32_t address, uint32_t value) override;
};

}  // namespace nue::legacy::dreamcast::system::onchip
