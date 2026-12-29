// DMAC: four channels that move data while the program does something else.
//
// A channel that asks for itself copies between two addresses, whatever is there. It has moved, at every moment, as many units as there was time for: a register that is read brings the bytes up to date first, and one
// event on the clock ends the transfer. A channel can also be asked by the serial port, a byte at a time. Channel 2 belongs to Holly, which moves its data itself and only asks where they are (DmaChannel2).
#pragma once

#include "nue_legacy/machine/clock.hpp"
#include "nue_legacy/machine/device.hpp"
#include "part.hpp"

#include <array>

namespace nue::legacy::dreamcast::system::onchip {

class Serial;

class Dma final : public Block {
public:
    Dma(Wiring& wiring, machine::Device& chip, Serial& serial);    // chip: the registers around it, which a channel can reach too
    ~Dma() override;
    uint32_t look(uint32_t address, bool taken) override;
    void write(uint32_t address, uint32_t value) override;
    void reset() override;

    void serial_asks();                                            // the serial port may want a byte, or have one

    // DmaChannel2
    bool open() const;
    uint32_t source() const;
    void finished(uint32_t bytes);

private:
    struct Channel {
        Channel(Dma& dma, unsigned n) : end([&dma, n](uint64_t) { dma.follow(n); }) {}
        machine::Event end;
        bool running = false;                                      // it asks for itself, and is on its way
        uint64_t begin = 0;                                        // when, and how many units have moved since
        uint32_t moved = 0;
        uint32_t code_first = 0, code_bytes = 0;                   // what has come to main memory since it was last told (Bus::wrote_code)
    };
    uint32_t& reg(unsigned n, uint32_t which) { return registers()[which + n * kDmaStep]; }
    uint32_t reg(unsigned n, uint32_t which) const { return registers()[which + n * kDmaStep]; }
    uint32_t left(unsigned n) const;                               // units; the register's 0 is 2^24 of them
    bool enabled(unsigned n) const;
    uint64_t unit_ticks(unsigned n) const;

    void begin(unsigned n);                                        // after its registers have changed
    void follow(unsigned n);
    void move(unsigned n, uint32_t units);
    void one(uint32_t from, uint32_t to, uint32_t bytes);
    void came(unsigned n, uint32_t address, uint32_t bytes);
    void tell(unsigned n);
    void end(unsigned n);                                          // the last unit has moved
    bool fits(unsigned n);                                         // false: an address is not a multiple of the unit, and all channels have stopped
    void announce(unsigned n);

    machine::Device& chip_;
    Serial& serial_;
    std::array<Channel, 4> channels_;
    bool moving_ = false;                                          // a channel writes to something that asks this one again
};

}  // namespace nue::legacy::dreamcast::system::onchip
