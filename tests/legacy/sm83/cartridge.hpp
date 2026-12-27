// The machine around a guest in the tests of the SM83: a ROM with one bank register at 2000-2FFF, flat memory from 8000 up, IF at FF0F and IE at FFFF as plain bytes, interrupts requested at given times, and a
// record of what the bus did in every machine cycle.
#pragma once

#include "nue_legacy/sm83/ops.hpp"
#include "nue_legacy/sm83/run.hpp"

#include <cstring>
#include <utility>
#include <vector>

namespace nue::legacy::sm83::test {

class Cartridge {
public:
    // direct: memory and ROM through the page pointers, as a console has them. Without it every access is a call and is recorded.
    explicit Cartridge(std::vector<uint8_t> rom, bool direct = false) : rom_(std::move(rom)), memory_(0x10000), direct_(direct) {
        c.pc = 0x0100;
        c.bus.user = this;
        c.bus.read = [](Context& x, uint16_t a) -> uint8_t { Cartridge& m = of(x); const uint8_t v = m.byte(a); m.record(1, a, v); return v; };
        c.bus.write = [](Context& x, uint16_t a, uint8_t v) { of(x).put(a, v); };
        c.bus.peek = [](const Context& x, uint16_t a) -> uint8_t { return static_cast<const Cartridge*>(x.bus.user)->byte(a); };
        c.bus.sync = [](Context& x) -> uint64_t { return of(x).sync(); };
        c.bus.stop = [](Context& x) { x.stopped = 1; attention(x); };
        select(1);
    }
    Cartridge(const Cartridge&) = delete;
    Cartridge& operator=(const Cartridge&) = delete;

    Context c;
    std::vector<std::pair<uint64_t, uint8_t>> requests;            // (time in ticks, bits of IF), by time
    unsigned interpreted = 0;                                      // instructions that had no translation (watch())
    void watch() { observer_.interpreting = [](void* user, const Context&) { ++static_cast<Cartridge*>(user)->interpreted; }; observer_.user = this; c.observer = &observer_; }

    uint8_t byte(uint16_t a) const {
        if (a < 0x4000) return rom_[a];
        if (a < 0x8000) return rom_[size_t(c.rom_bank[1]) * 0x4000 + (a & 0x3FFF)];
        return a == 0xFF0F ? c.iflag : a == 0xFFFF ? c.ie : memory_[a];
    }
    // What the bus did, one hash for all cycles up to now (guests.hpp, `bus`).
    uint64_t bus_hash() {
        log_.resize(size_t(c.now / c.mcycle) * 4);
        return rom_hash(log_.data(), log_.size());
    }
    const std::vector<uint8_t>& rom() const { return rom_; }
    std::vector<uint8_t> memory() const { std::vector<uint8_t> m = memory_; m[0xFF0F] = c.iflag; m[0xFFFF] = c.ie; return m; }

private:
    static Cartridge& of(Context& x) { return *static_cast<Cartridge*>(x.bus.user); }
    void record(uint8_t kind, uint16_t a, uint8_t v) {             // the access belongs to the machine cycle that begins now
        const size_t at = size_t(c.now / c.mcycle) * 4;
        if (log_.size() < at + 4) log_.resize(at + 4);
        log_[at] = kind;
        log_[at + 1] = uint8_t(a);
        log_[at + 2] = uint8_t(a >> 8);
        log_[at + 3] = v;
    }
    void put(uint16_t a, uint8_t v) {
        record(2, a, v);
        if (a >= 0x2000 && a < 0x3000) { select(v); attention(c); }
        else if (a == 0xFF0F) { c.iflag = v; attention(c); }
        else if (a == 0xFFFF) { c.ie = v; attention(c); }
        else if (a >= 0x8000) memory_[a] = v;
    }
    void select(unsigned bank) {
        c.rom_bank[1] = uint16_t(bank % (rom_.size() / 0x4000));
        if (!direct_) return;
        for (unsigned p = 0; p < 4; ++p) { c.bus.read_page[p] = rom_.data() + p * 0x1000; c.bus.read_page[4 + p] = rom_.data() + size_t(c.rom_bank[1]) * 0x4000 + p * 0x1000; }
        for (unsigned p = 8; p < 15; ++p) c.bus.read_page[p] = c.bus.write_page[p] = memory_.data() + p * 0x1000;
    }
    uint64_t sync() {
        while (next_ < requests.size() && requests[next_].first <= c.now) c.iflag |= requests[next_++].second;
        return next_ < requests.size() ? requests[next_].first : UINT64_MAX;
    }

    std::vector<uint8_t> rom_, memory_, log_;
    size_t next_ = 0;
    bool direct_;
    Observer observer_;
};

// A cartridge with one of the guests of guests.hpp, ready to run.
template <class Guest> inline void prepare(Cartridge& m, const Guest& g) {
    m.c.sp = g.sp;
    if (g.request.cycle) m.requests.push_back({uint64_t(g.request.cycle) * 8, g.request.bits});
}

}  // namespace nue::legacy::sm83::test
