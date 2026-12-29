// From the disc drive into memory. The drive says how much it has ready: when it has less than the bus could take, the transfer waits, and goes on when the drive raises its line again.
#pragma once

#include "transfer.hpp"

#include <cstdint>

namespace nue::legacy::dreamcast::system::holly {

class Disc {
public:
    explicit Disc(Wiring& wiring);
    void reset() { flow_.drop(); }

    void enable(uint32_t value);                                   // SB_GDEN
    void start(uint32_t value);                                    // SB_GDST
    void drive_is_ready() { flow_.go_on(); }                       // kGdRom
    void show();

private:
    uint32_t move(uint32_t at, uint32_t bytes);
    void count(uint32_t moved);
    void over();
    void end();

    Wiring& wiring_;
    uint32_t to_ = 0;
    bool too_long_ = false;                                        // it leaves the memory that the program allows: it goes as far as that
    Flow flow_;
};

}  // namespace nue::legacy::dreamcast::system::holly
