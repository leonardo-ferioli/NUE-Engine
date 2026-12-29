// A drive of the tests with its mechanism, the console around it, and the program's side of its registers.
#pragma once

#include "gdrom_disc.hpp"
#include "holly_support.hpp"

#include "gdrom/unit.hpp"

#include <array>

namespace nue::legacy::dreamcast::test {

// The first moment at which `sectors` sectors of music have passed.
inline uint64_t music(uint64_t sectors) { return (sectors * kClock + 74) / 75; }

struct DriveRig {
    explicit DriveRig(TestDisc on_it = gd_rom(), const system::GdDriveSettings& settings = round_times()) : disc(std::move(on_it)), drive(bus, settings), unit(drive.unit()) { drive.set_disc(&disc); }
    HollyBus bus;
    TestDisc disc;
    system::GdDrive drive;
    system::gdrom::Unit& unit;

    // ---- registers, by the low byte of their address
    uint32_t in(uint32_t low, unsigned bytes = 1) { return uint32_t(drive.read(0x005F7000u | low, bytes)); }
    void out(uint32_t low, uint32_t value, unsigned bytes = 1) { drive.write(0x005F7000u | low, value, bytes); }
    uint32_t alternate() { return in(0x18); }                      // the state, and the interrupt stays
    uint32_t status() { return in(0x9C); }
    void send(const std::array<uint8_t, 12>& packet) {
        out(0x9C, 0xA0);
        for (unsigned i = 0; i < 12; i += 2) out(0x80, packet[i] | uint32_t(packet[i + 1]) << 8, 2);
    }
    bool interrupt() const { return bus.lines.count(kGdRom) != 0; }
    // Everything that the drive wants to give through the data register, piece by piece, as a program takes it that waits for each interrupt. `pieces` gets their sizes.
    std::vector<uint8_t> take(std::vector<uint32_t>* pieces = nullptr) {
        std::vector<uint8_t> bytes;
        for (;;) {
            while (!interrupt() && bus.clock().next() != UINT64_MAX) bus.clock().skip();
            if (!interrupt()) return bytes;
            if (!(status() & 0x08)) return bytes;                  // that was the end
            const uint32_t count = in(0x90) | in(0x94) << 8;
            if (pieces) pieces->push_back(count);
            for (uint32_t i = 0; i < count; i += 2) {
                const uint32_t v = in(0x80, 2);
                bytes.push_back(uint8_t(v));
                if (i + 1 < count) bytes.push_back(uint8_t(v >> 8));
            }
        }
    }
};

}  // namespace nue::legacy::dreamcast::test
