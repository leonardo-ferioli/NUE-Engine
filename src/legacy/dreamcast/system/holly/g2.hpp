// One of the four channels of the G2 bus: main memory to or from sound memory (the first), the two for the expansion port, and one that only development kits have a use for.
#pragma once

#include "transfer.hpp"

#include <cstdint>

namespace nue::legacy::dreamcast::system::holly {

class G2Channel {
public:
    G2Channel(Wiring& wiring, unsigned index);
    void reset() { flow_.drop(); }

    void write(uint32_t address, uint32_t value);                  // one of its registers whose writes do something
    uint32_t suspended() const;                                    // the register for suspending, as it is read
    void event();                                                  // one that SB_G2DTNRM or SB_G2DTEXT names has happened
    void show();

private:
    uint32_t& reg(uint32_t of_the_first) { return wiring_.registers[of_the_first + index_ * kG2Step]; }
    uint32_t reg(uint32_t of_the_first) const { return wiring_.registers[of_the_first + index_ * kG2Step]; }
    void begin();
    uint32_t move(uint32_t at, uint32_t bytes);
    void count(uint32_t moved);
    void over();
    void end();

    Wiring& wiring_;
    const unsigned index_;
    uint32_t memory_ = 0, device_ = 0;                             // where it began, at both ends
    bool to_memory_ = false, too_long_ = false;
    Flow flow_;
};

}  // namespace nue::legacy::dreamcast::system::holly
