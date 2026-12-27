// The telephone line between the modem (net/modem, which the program drives) and whoever picks up at the other end: the provider with its PPP (net/ppp), another console, a test.
#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>

namespace nue::legacy::dreamcast::net {

class LineEnd {
public:
    virtual ~LineEnd() = default;
    virtual bool answers(const std::string& digits) = 0;           // the program dialled this number. False: it rings and nobody picks up
    virtual void hung_up() = 0;                                    // by the program
    virtual bool holds() const = 0;                                // false: this end hung up, and the modem loses its carrier
    // What goes over the line once the two ends agree: bytes in order, none lost. When the program does error correction itself (V.42) the modem module has ended it already.
    virtual void from_guest(std::span<const uint8_t> bytes) = 0;
    virtual size_t to_guest(std::span<uint8_t> out) = 0;           // as many as there are and fit. The modem asks at the speed of the line
};

}  // namespace nue::legacy::dreamcast::net
