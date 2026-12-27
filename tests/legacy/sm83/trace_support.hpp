// The cartridge of the emitter's tests with two things that consoles have and that code in memory depends on: work memory is there twice (E000 to FDFF is C000 to DDFF), and the write that starts a transfer to object
// memory makes the running code look at the time.
#pragma once

#include "emit_support.hpp"
#include "trace_guests.hpp"

#include "nue_legacy/sm83/trace.hpp"

namespace nue::legacy::sm83::test {

class Console : public Recorder {
public:
    explicit Console(std::vector<uint8_t> rom) : Recorder(std::move(rom)), read_(c.bus.read), write_(c.bus.write), peek_(c.bus.peek) {
        c.bus.read = [](Context& x, uint16_t a) -> uint8_t { return of(x).read_(x, home(a)); };
        c.bus.write = [](Context& x, uint16_t a, uint8_t v) {
            of(x).write_(x, home(a), v);
            if (a == 0xFF46) attention(x);
        };
        c.bus.peek = [](const Context& x, uint16_t a) -> uint8_t { return of(x).peek_(x, home(a)); };
    }
    static uint16_t home(uint16_t a) { return a >= 0xE000 && a < 0xFE00 ? uint16_t(a - 0x2000) : a; }
    // A byte put there from outside: no time passes, and nothing is recorded.
    void put(uint16_t a, uint8_t v) {
        const size_t before = accesses.size();
        c.bus.write(c, a, v);
        accesses.resize(before);
    }

private:
    static Console& of(const Context& x) { return static_cast<Console&>(*static_cast<Cartridge*>(x.bus.user)); }
    uint8_t (*read_)(Context&, uint16_t);
    void (*write_)(Context&, uint16_t, uint8_t);
    uint8_t (*peek_)(const Context&, uint16_t);
};

// Instructions that have no translation whatever a trace says: the one behind a HALT whose opcode is read twice, opcodes that do not exist, and what lies across two banks or two kinds of memory.
inline bool never_translated(const Context& x) {
    const uint8_t bytes[3] = {peek(x, x.pc), peek(x, uint16_t(x.pc + 1)), 0};
    const isa::Instruction i = isa::decode(x.pc, bytes);
    if (x.halt_bug || !(i.flags & isa::kExists)) return true;
    const uint32_t end = uint32_t(x.pc) + i.length;
    for (const uint32_t border : {0x4000u, 0x8000u, 0xA000u, 0xC000u, 0xD000u, 0xE000u, 0xF000u, 0xFE00u, 0x10000u}) if (x.pc < border && border < end) return true;
    return false;
}

// Listens in the place of the recorder's own observer, and tells these from the ones that a trace should have settled.
class Listener {
public:
    explicit Listener(Console& m) : m_(m) {
        observer_.user = this;
        observer_.interpreting = [](void* user, const Context& x) {
            Listener& l = *static_cast<Listener*>(user);
            ++l.m_.interpreted;
            l.m_.expect_fetch(x);
            if (never_translated(x)) return;
            if (l.left++ == 0) l.first = x.pc;
        };
        m.c.observer = &observer_;
    }
    Listener(const Listener&) = delete;
    Listener& operator=(const Listener&) = delete;
    unsigned left = 0;                                             // interpreted, and nobody knows why
    uint16_t first = 0;                                            // where the first of them was

private:
    Console& m_;
    Observer observer_;
};

inline bool same_state(const Context& c, const Context& expected, const char* name, const char* what) {
    const char* const field = difference(c, expected);
    if (field) std::printf("  %s, %s: %s differs (pc %04X, %04X; now %llu, %llu)\n", name, what, field, c.pc, expected.pc, static_cast<unsigned long long>(c.now), static_cast<unsigned long long>(expected.now));
    return !field;
}

}  // namespace nue::legacy::sm83::test
