// The part of the bus controller that keeps memory fresh: a counter that starts again whenever it has reached a value, and one that counts how often that was. Memory does not need it here, but programs that set the
// bus up wait until some refreshes are over.
#pragma once

#include "part.hpp"

namespace nue::legacy::dreamcast::system::onchip {

class Refresh final : public Block {
public:
    using Block::Block;
    uint32_t look(uint32_t address, bool taken) override;
    void write(uint32_t address, uint32_t value) override;
    void reset() override { begin(); }

private:
    uint64_t period() const;                                       // processor cycles for each count; 0: it stands
    void follow();
    void begin() { if (const uint64_t each = period()) since_ = wiring_.now() / each; }

    uint64_t since_ = 0;                                           // in counts of the present clock
};

}  // namespace nue::legacy::dreamcast::system::onchip
