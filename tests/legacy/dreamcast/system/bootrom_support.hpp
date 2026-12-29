// The boot ROM's functions for the disc on a drive of the tests, without a processor: what a program would do, and what it would be called back with.
#pragma once

#include "gdrom_support.hpp"

#include "bootrom/disc_services.hpp"

#include <array>
#include <cstdint>
#include <vector>

namespace nue::legacy::dreamcast::test {

inline constexpr uint32_t kBuffer = 0x8C020000, kBufferInside = 0x0C020000;                    // as a program writes it, and on the bus

struct ServiceRig : DriveRig {
    explicit ServiceRig(TestDisc on_it = gd_rom(), const system::GdDriveSettings& drive_settings = round_times(), const system::BootRomSettings& how = {})
        : DriveRig(std::move(on_it), drive_settings), rom(how), services(bus, unit, rom), flags(bus) {
        bus.devices.add(0x005F6900, 4, flags, "interrupt flags");
        std::fill(bus.bytes().begin(), bus.bytes().end(), uint8_t(0xCC));
    }
    const system::BootRomSettings rom;
    system::bootrom::DiscServices services;
    Recorder flags;                                                // what is written to Holly's
    std::vector<system::bootrom::GuestCall> calls;                 // the program was called back with these
    uint32_t words[4] = {};                                        // of the last check()

    int32_t send(uint32_t command, const std::array<uint32_t, 4>& p = {}) { return services.send(command, p.data()); }
    int32_t check(int32_t id) {
        std::fill_n(words, 4, 0xDDDDDDDDu);
        return services.check(id, words);
    }
    void work() {
        const system::bootrom::GuestCall c = services.serve();
        if (!c.function) return;
        calls.push_back(c);
        services.called();
    }
    // From sending to the end, as a program does it that has nothing else to do. The answer that is not "working".
    int32_t run(uint32_t command, const std::array<uint32_t, 4>& p = {}) {
        const int32_t id = send(command, p);
        for (unsigned turns = 0; turns < 1000; ++turns) {
            work();
            if (const int32_t answer = check(id); answer != system::bootrom::kWorking) return answer;
            if (bus.clock().next() != UINT64_MAX) bus.clock().skip();
            else bus.advance(kSectorTime);
        }
        return -99;
    }
    // The answer was "failed", for this reason.
    bool failed(uint32_t command, const std::array<uint32_t, 4>& p, uint32_t key, uint32_t code) { return run(command, p) == system::bootrom::kFailed && words[0] == key && words[1] == code; }

    std::vector<uint8_t> memory(uint32_t inside, uint32_t count) {
        std::vector<uint8_t> bytes(count);
        bus.read_block(inside, bytes.data(), count);
        return bytes;
    }
    uint32_t word(uint32_t inside) { return uint32_t(bus.read(inside, 4)); }
    bool untouched(uint32_t inside, uint32_t count) {
        for (uint8_t b : memory(inside, count)) if (b != 0xCC) return false;
        return true;
    }
};

inline std::vector<uint8_t> part(const std::vector<uint8_t>& bytes, size_t begin, size_t count) { return {bytes.begin() + std::ptrdiff_t(begin), bytes.begin() + std::ptrdiff_t(begin + count)}; }

}  // namespace nue::legacy::dreamcast::test
