// Channel 2: from memory to what the tile accelerator takes. Holly has the destination and the length, the processor's own controller the source and the last word.
#pragma once

#include "transfer.hpp"

#include <cstdint>

namespace nue::legacy::dreamcast::system::holly {

class Channel2 {
public:
    explicit Channel2(Wiring& wiring);
    void reset() { flow_.drop(); }

    void start(uint32_t value);                                    // SB_C2DST
    void show();                                                   // brings the registers that count up to date

private:
    uint32_t move(uint32_t at, uint32_t bytes);
    void count(uint32_t moved);
    void end();

    Wiring& wiring_;
    uint32_t from_ = 0, to_ = 0;
    bool texture_ = false, frame_order_ = false;
    Flow flow_;
};

}  // namespace nue::legacy::dreamcast::system::holly
