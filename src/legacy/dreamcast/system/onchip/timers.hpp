// TMU: three counters of 32 bits that go down, begin again at a value of the program's when they are through, and may ask for an interrupt then.
//
// Nothing counts them. A counter is known at one moment, and is worked out from guest time when somebody looks. Only an underflow that shall interrupt is an event on the clock, and only the next one: the flag stays up
// until the program clears it, and until then a further one changes nothing.
#pragma once

#include "nue_legacy/machine/clock.hpp"
#include "part.hpp"

#include <array>

namespace nue::legacy::dreamcast::system::onchip {

class Timers final : public Block {
public:
    explicit Timers(Wiring& wiring);
    ~Timers() override;
    uint32_t look(uint32_t address, bool taken) override;
    void write(uint32_t address, uint32_t value) override;
    void reset() override;

private:
    struct Timer {
        Timer(Timers& timers, unsigned n) : underflow([&timers, n](uint64_t) { timers.follow(n); }) {}
        machine::Event underflow;
        uint64_t since = 0;                                        // when the value in TCNT was right, in counts of the timer's clock
    };
    bool runs(unsigned n) const { return registers()[kTstr] >> n & 1; }
    uint64_t period(unsigned n) const;                             // processor cycles for each count; 0: a clock that never comes
    void begin(unsigned n);                                        // the value in TCNT is right now
    void follow(unsigned n);                                       // brings TCNT, the flag, the line and the event up to now
    void count(unsigned n);
    void announce(unsigned n);

    std::array<Timer, 3> timers_;
};

}  // namespace nue::legacy::dreamcast::system::onchip
