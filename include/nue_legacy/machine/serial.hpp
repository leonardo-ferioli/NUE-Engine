// A serial line, byte by byte: between the serial port on a processor's chip (dreamcast/system/onchip: SCIF; saturn/system/onchip: SCI) and what is plugged into it (dreamcast/net/link, saturn/net/link: another
// console). Neither side knows the other's module; whoever puts the console together connects them. Everything happens on the guest's thread.
//
//   chip.connect(&cable);  cable.connect(&chip);
//   ... the program writes its send register: after byte_ticks() the port calls cable.receive(value)
#pragma once

#include <cstdint>

namespace nue::legacy::machine {

class SerialEnd {
public:
    virtual ~SerialEnd() = default;
    // A byte came over the line: its last bit is over now.
    virtual void receive(uint8_t value) = 0;
    // Whether this end has room for another byte. The sender may ask before it sends (the flow control lines); one that does not ask loses what does not fit.
    virtual bool ready() { return true; }
};

class SerialPort : public SerialEnd {                              // the one on the chip
public:
    virtual void connect(SerialEnd* other) = 0;                    // null: nothing is plugged in, and what is sent is lost
    virtual uint64_t byte_ticks() const = 0;                       // guest time that a byte takes with the present settings of the port
};

}  // namespace nue::legacy::machine
