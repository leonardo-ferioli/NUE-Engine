// The adapter alone on a bench: a clock that moves when told, a cable whose other end is the test.
#pragma once
#include "broadband/adapter.hpp"
#include "exi.hpp"
#include "nue_legacy/dol/bridge/testing.hpp"

#include <algorithm>
#include <cstddef>
#include <deque>

namespace bench {
using namespace nue::legacy;
using namespace nue::legacy::gamecube;
using exi::Bytes;

struct Cable final : bba::Wire {
    std::vector<Bytes> sent;
    std::deque<Bytes> coming;
    int resets = 0;
    void transmit(std::span<const uint8_t> frame) override { sent.emplace_back(frame.begin(), frame.end()); }
    std::span<const uint8_t> waiting() override { return coming.empty() ? std::span<const uint8_t>() : std::span<const uint8_t>(coming.front()); }
    void taken() override { coming.pop_front(); }
    void reset() override { ++resets; }
};

constexpr uint8_t kMac[6] = {0x00, 0x09, 0xBF, 0x11, 0x22, 0x33};

struct Bench {
    dol::ManualClock clock;
    Cable cable;
    int changes = 0;
    bba::Adapter adapter{clock, cable, kMac, [this] { ++changes; }};
    exi::Driver driver{adapter};

    void microseconds(uint64_t n) { clock.advance(clock.microseconds(n)); }
    void come(Bytes frame) {
        cable.coming.push_back(std::move(frame));
        adapter.look();
        microseconds(200);
    }
    // As a driver leaves the chip: the ring from page 1 to `last`, everything heard that is for this address or for everybody.
    void begin(uint32_t last = 15) {
        driver.chip_write(0x00, 1);
        driver.chip_write(0x00, 0);
        driver.chip_write(0x0A, 1, 2);                       // BP, RWP, RRP, RHBP
        driver.chip_write(0x16, 1, 2);
        driver.chip_write(0x18, 1, 2);
        driver.chip_write(0x1A, last, 2);
        driver.chip_write(0x01, 0x10);                       // everybody's too, an interrupt for each
        driver.chip_write(0x08, 0xFF);
        driver.adapter_write(0x02, 0x80);
        driver.chip_write(0x00, 0x08);                       // listen
    }
};

// A frame for `to` whose data is a count from `first` on.
inline Bytes frame(const uint8_t (&to)[6], size_t bytes, uint8_t first = 0) {
    Bytes f(to, to + 6);
    f.insert(f.end(), {2, 0, 0, 0, 0, 9, 0x08, 0x00});
    while (f.size() < bytes) f.push_back(uint8_t(first + f.size() - 14));
    return f;
}

}  // namespace bench
