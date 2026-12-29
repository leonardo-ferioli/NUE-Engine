// Between main memory and the PowerVR2: its registers (a palette, a fog table) or video memory, both ways.
#pragma once

#include "transfer.hpp"

#include <cstdint>

namespace nue::legacy::dreamcast::system::holly {

class PowerVr {
public:
    explicit PowerVr(Wiring& wiring);
    void reset() { flow_.drop(); }

    void enable(uint32_t value);                                   // SB_PDEN
    void start(uint32_t value);                                    // SB_PDST
    void event();                                                  // one that SB_PDTNRM or SB_PDTEXT names has happened
    void show();

private:
    void begin();
    uint32_t move(uint32_t at, uint32_t bytes);
    void count(uint32_t moved);
    void over();
    void end();

    Wiring& wiring_;
    uint32_t memory_ = 0, chip_ = 0;                               // where it began, at both ends
    bool to_memory_ = false, too_long_ = false;
    Flow flow_;
};

}  // namespace nue::legacy::dreamcast::system::holly
