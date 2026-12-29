// The program at the other end of the chip, for the tests of the FIFO: puts objects into instance memory and handles into their table, brings channel 0 in, and writes
// methods into a ring in RAM. Everything goes through the registers, as from a game.
#pragma once
#include "recording_renderer.hpp"
#include "legacy/xbox/test_machine.hpp"
#include "nue_legacy/xbox/gfx/nv2a.hpp"

#include <initializer_list>

namespace xbox_test {

inline constexpr uint32_t kRing = 0x10000, kRingBytes = 0x4000;     // of the pushbuffer in RAM
enum : uint32_t { kHandle3d = 0x3D, kHandleRam = 0x100 /* all of RAM, to and from */, kHandle2d = 0x140 /* plus the class */ };

// The first word of a run of methods.
inline uint32_t methods(uint32_t subchannel, uint32_t method, uint32_t count) { return count << 18 | subchannel << 13 | method; }
inline uint32_t same_method(uint32_t subchannel, uint32_t method, uint32_t count) { return 0x40000000 | methods(subchannel, method, count); }
inline uint32_t bits(float f) { uint32_t u; std::memcpy(&u, &f, 4); return u; }

class ChipGuest {
public:
    explicit ChipGuest(bool threaded, uint32_t ram_bytes = 1u << 20) : machine(ram_bytes), chip(machine, renderer, {.threaded = threaded, .refresh = 60}) {}

    TestMachine machine;
    RecordingRenderer renderer;
    nue::legacy::xbox::gfx::Nv2a chip;

    uint32_t reg(uint32_t offset) { return chip.read(offset, 4); }
    void reg(uint32_t offset, uint32_t value) { chip.write(offset, 4, value); }
    uint32_t ram32(uint32_t at) { return machine.ram().read32(at); }
    void ram32(uint32_t at, uint32_t value) { machine.ram().write32(at, value); }

    // An object of four words with a handle. Returns its place in instance memory.
    uint32_t object(uint32_t handle, uint32_t engine, std::initializer_list<uint32_t> words) {
        const uint32_t at = next_;
        next_ += 0x10;
        uint32_t n = 0;
        for (uint32_t w : words) reg(0x700000 + at + 4 * n++, w);
        reg(0x710000 + 8 * (handle & 0x1FF), handle);
        reg(0x710000 + 8 * (handle & 0x1FF) + 4, 0x80000000 | engine << 16 | at >> 4);
        return at;
    }
    uint32_t memory(uint32_t handle, uint32_t base, uint32_t limit) { return object(handle, 1, {0x3D | 0xB000 | (base & 0xFFF) << 20, limit, (base & 0xFFFFF000) | 3}); }

    // Channel 0 with a pushbuffer in RAM, its context in PGRAPH, the 3D class on subchannel 0. Interrupts are enabled everywhere.
    void start(bool context = true) {
        const uint32_t all = machine.ram().size() - 1;
        reg(0x140, 1);
        reg(0x2140, 0x01111111);
        reg(0x400140, 0xFFFFFFFF);
        reg(0x2210, 0x03000100);
        const uint32_t ram = memory(kHandleRam, 0, all);
        object(kHandle3d, 1, {0x97});
        reg(0x322C, ram >> 4);
        reg(0x3204, 0x100);
        if (context) { reg(0x400148, 1); reg(0x400144, 0x10010100); }
        reg(0x400720, 1);
        reg(0x800040, kRing);
        reg(0x800044, kRing);
        put = kRing;
        reg(0x3200, 1);
        reg(0x3250, 1);
        reg(0x3220, 1);
    }
    // Words into the ring, without telling the chip.
    void write(std::initializer_list<uint32_t> words) { for (uint32_t w : words) { ram32(put, w); put += 4; } }
    void write(const std::vector<uint32_t>& words) { for (uint32_t w : words) { ram32(put, w); put += 4; } }
    void kick() { reg(0x800040, put); }
    // Words, and until the chip stands still.
    template <class Words> void push(const Words& words) { write(words); kick(); chip.finish(); }
    void push(std::initializer_list<uint32_t> words) { write(words); kick(); chip.finish(); }
    bool empty() { return reg(0x800044) == put && reg(0x400700) == 0; }

    uint32_t put = kRing;

private:
    uint32_t next_ = 0x12000;                                       // behind the table of handles and the contexts of the channels
};

}  // namespace xbox_test
