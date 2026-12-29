// What is at the other end of the adapter's cable, as the chip sees it: frames go out and frames come in. The network of usernet/ is one; tests have others.
#pragma once
#include <cstddef>
#include <cstdint>
#include <span>

namespace nue::legacy::gamecube::bba {

class Wire {
public:
    virtual ~Wire() = default;
    // A frame is destination, source, type and data. The four bytes of its checksum belong to the chip: they are neither here nor there.
    virtual void transmit(std::span<const uint8_t> frame) = 0;
    virtual std::span<const uint8_t> waiting() = 0;          // the next frame for the guest; empty: none. It waits until taken(), however long that is: nothing is lost
    virtual void taken() = 0;
    virtual void reset() = 0;                                // the guest's driver starts the chip anew
};

// How long a frame is on a cable of 100 Mbit/s, in ticks: with what goes before it, its checksum and the gap after it.
inline uint64_t wire_ticks(size_t frame, uint64_t rate) {
    const uint64_t bytes = (frame < 60 ? 60 : frame) + 8 + 4 + 12;
    return bytes * 80 * rate / 1000000000 + 1;
}

}  // namespace nue::legacy::gamecube::bba
