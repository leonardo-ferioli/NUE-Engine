// INTC: how urgent each device on the chip is. The program gives a level to each group of lines (IPRA to IPRC); 0 keeps it quiet.
#pragma once

#include "nue_legacy/sh/interrupts.hpp"
#include "part.hpp"

namespace nue::legacy::dreamcast::system::onchip {

class InterruptLevels final : public Block {
public:
    using Block::Block;
    void write(uint32_t address, uint32_t value) override;
    void reset() override { up_ = 0; }

    void raise(unsigned line);
    void lower(unsigned line);
    sh::Interrupt pending() const;

private:
    uint32_t up_ = 0;                                              // lines, from kFirstLine on
};

}  // namespace nue::legacy::dreamcast::system::onchip
