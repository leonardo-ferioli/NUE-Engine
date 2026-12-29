// The processor's two counters for measuring, 48 bits wide. They can count forty kinds of things; the one that programs use as a clock is time, in processor cycles, and that is the one there is here.
#pragma once

#include "part.hpp"

namespace nue::legacy::dreamcast::system::onchip {

class Performance final : public Block {
public:
    using Block::Block;
    uint32_t look(uint32_t address, bool taken) override;
    void write(uint32_t address, uint32_t value) override;
    void reset() override;

private:
    struct Counter {
        uint64_t count = 0;                                        // when it was last looked at
        uint64_t since = 0;
    };
    bool counts(unsigned n) const;
    void follow(unsigned n);

    Counter counters_[2];
};

}  // namespace nue::legacy::dreamcast::system::onchip
