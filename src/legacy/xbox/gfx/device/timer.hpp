// PTIMER's clock: runs with the console's time, at the core clock times the ratio of the denominator and numerator registers, and compares itself with the alarm.
#pragma once
#include <cstdint>

namespace nue::legacy::xbox::gfx {

struct Chip;

// Everything here is called on the processor's thread.
class Timer {
public:
    explicit Timer(Chip& chip) : chip_(chip) {}
    uint64_t ticks() const;                                         // 56 bits that the two time registers show, one tick is 32 of the low register's units
    void set_ticks(uint64_t ticks);
    // Before the core clock or the ratio changes: from here on the time runs at the new speed, without a jump.
    void keep() { set_ticks_only(ticks()); }
    void set_alarm(uint32_t value);
    void check();                                                   // raises the interrupt when the alarm's time has passed
    void schedule();                                                // has check() called when it will

private:
    void set_ticks_only(uint64_t ticks);
    Chip& chip_;
    uint64_t base_ns_ = 0, base_ticks_ = 0;
    uint64_t alarm_at_ = 0;                                         // in ticks
    bool alarm_set_ = false;
    uint32_t serial_ = 0;                                           // of the call that is on its way: an older one does nothing
};

}  // namespace nue::legacy::xbox::gfx
