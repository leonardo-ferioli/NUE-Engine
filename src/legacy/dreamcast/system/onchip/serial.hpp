// SCIF, the serial port at the back of the console: a queue of 16 bytes for each direction, flags that say how full they are, and the wires that hold the other side up.
//
// A byte takes as long as its bits do at the speed the program chose: it is an event on the clock, and arrives at the other end when its last bit is over. When nothing is plugged in, what the program sends is text for
// whoever debugs it, and goes to the log line by line.
#pragma once

#include "nue_legacy/machine/clock.hpp"
#include "nue_legacy/machine/serial.hpp"
#include "part.hpp"

#include <deque>
#include <functional>
#include <string>

namespace nue::legacy::dreamcast::system::onchip {

class Serial final : public Block, public machine::SerialPort {
public:
    explicit Serial(Wiring& wiring);
    ~Serial() override;
    uint32_t look(uint32_t address, bool taken) override;
    void write(uint32_t address, uint32_t value) override;
    void reset() override;

    // machine::SerialPort
    void connect(machine::SerialEnd* other) override;
    uint64_t byte_ticks() const override;
    void receive(uint8_t value) override;                          // from the other end
    bool ready() override;                                         // RTS

    // For the DMA controller: whether the port asks it for a byte, or for having one taken; and that it did, which clears the flags that a program has to clear by itself.
    bool wants_byte() const;
    bool has_byte() const;
    void served(bool taken);
    std::function<void()> asks;                                    // one of the two may be true now

private:
    uint64_t bit_ticks() const;
    uint32_t send_mark() const;                                    // so many bytes left in the queue, or fewer: the program shall write more (TDFE)
    uint32_t receive_mark() const;                                 // so many bytes there, or more: the program shall fetch them (RDF)
    void put(uint8_t value);                                       // a byte has arrived
    void send(uint64_t from);                                      // begins the next byte, if there is one and it may go
    void sent(uint64_t when);
    void settle();                                                 // flags, lines and the DMA controller, after anything has changed
    void print(uint8_t value);
    void end_line();

    machine::SerialEnd* other_ = nullptr;
    std::deque<uint8_t> out_, in_;
    uint8_t shifting_ = 0;                                         // the byte whose bits are on the wire
    enum class Wire : uint8_t { idle, busy, held } wire_ = Wire::idle;                    // held: the other end has no room, and is asked again
    machine::Event byte_over_, quiet_;
    uint64_t last_received_ = 0;
    uint32_t seen_ = 0;                                            // flags that the program has read as 1: only those can it clear
    std::string line_;
};

}  // namespace nue::legacy::dreamcast::system::onchip
