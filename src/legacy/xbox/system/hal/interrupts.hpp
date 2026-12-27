// The interrupt controller, as far as a title can tell: which line has a routine, and which lines are masked. KeConnectInterrupt and KeDisconnectInterrupt (ke/) go through here
// and not straight to the processor, because a title may mask a line whose routine stays connected (HalDisableSystemInterrupt), and has to get that routine back:
//
//   k.state<hal::InterruptLines>().connect(k.processor(), line, interrupt)
#pragma once
#include "kernel.hpp"

namespace nue::legacy::xbox::system::hal {

inline constexpr uint32_t kFirstVector = 0x30;              // of line 0
inline constexpr uint32_t kHighestLine = 26;                // the level of a line is this minus its number

class InterruptLines {
public:
    bool connect(Processor& p, uint32_t line, uint32_t kinterrupt);     // and opens the line. False: it has a routine already
    void disconnect(Processor& p, uint32_t line);                       // and masks it
    void enable(Processor& p, uint32_t line);
    void disable(Processor& p, uint32_t line);
    uint32_t routine(uint32_t line) const { return line < 32 ? routines_[line] : 0; }     // its KInterrupt, 0: none
    bool enabled(uint32_t line) const { return line < 32 && (open_ >> line & 1); }

private:
    uint32_t routines_[32] = {};
    uint32_t open_ = 0;
};

}  // namespace nue::legacy::xbox::system::hal
