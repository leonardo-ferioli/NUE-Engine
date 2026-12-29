// What the tests of the machine put around it: devices that remember who touched them, a taker of the graphics pipe, and short ways to a guest.
#pragma once
#include "nue_legacy/dol/bridge/guest.hpp"

#include <cstdio>
#include <cstdlib>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace nue::legacy::dol::test {

struct FakeDevice final : Device {
    struct Access {
        char kind;                                  // r, w
        uint32_t offset, value, bytes;
        bool operator==(const Access&) const = default;
    };
    std::vector<Access> log;
    std::map<uint32_t, uint32_t> values;
    uint32_t read(uint32_t offset, uint32_t bytes) override {
        const auto v = values.find(offset);
        const uint32_t value = v == values.end() ? 0 : v->second;
        log.push_back({'r', offset, value, bytes});
        return value;
    }
    void write(uint32_t offset, uint32_t value, uint32_t bytes) override {
        log.push_back({'w', offset, value, bytes});
        values[offset] = value;
    }
};

struct FakePipe final : PipeTarget {
    std::vector<uint8_t> bytes;
    size_t blocks = 0;
    void pipe(std::span<const uint8_t> more) override {
        if (more.size() != 32) std::printf("  a block of %u bytes\n", unsigned(more.size()));
        else ++blocks;
        bytes.insert(bytes.end(), more.begin(), more.end());
    }
};

inline std::unique_ptr<Guest> make_guest(bool wii = false, bool real_time = false, uint32_t loop_budget = 64) {
    GuestDesc d;
    d.wii = wii;
    if (wii) d.bus_clock = 243000000;
    d.real_time = real_time;
    d.loop_budget = loop_budget;
    std::string error;
    std::unique_ptr<Guest> g = Guest::create(d, &error);
    if (!g) {
        std::printf("no guest: %s\n", error.c_str());
        std::exit(1);
    }
    return g;
}

// ---- as recompiled code does it
inline uint64_t load(Guest& g, uint32_t address, uint32_t bytes) { return g.context().hooks->load(g.context(), g.base(), address, bytes); }
inline void store(Guest& g, uint32_t address, uint64_t value, uint32_t bytes) { g.context().hooks->store(g.context(), g.base(), address, value, bytes); }
inline uint32_t mfspr(Guest& g, uint32_t n) { return g.context().hooks->mfspr(g.context(), n); }
inline void mtspr(Guest& g, uint32_t n, uint32_t value) { g.context().hooks->mtspr(g.context(), n, value); }
inline void poll(Guest& g) { g.context().hooks->poll(g.context(), g.base()); }
inline void mtmsr(Guest& g, uint32_t value) {
    const uint32_t old = g.context().msr;
    g.context().msr = value;
    g.context().hooks->msr_changed(g.context(), g.base(), old);
}

// ---- memory at an address of the program
inline uint32_t get(Guest& g, uint32_t address) { return ppc::from_be<uint32_t>(g.base() + address); }
inline void put(Guest& g, uint32_t address, uint32_t value) { ppc::to_be<uint32_t>(g.base() + address, value); }

}  // namespace nue::legacy::dol::test
