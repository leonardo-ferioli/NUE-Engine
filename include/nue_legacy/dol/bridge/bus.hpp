// What the hardware modules of GameCube and Wii are written against. A module owns the registers it gives meaning to and nothing else: it is handed the interrupt
// line, the clock and the memory, and is attached to the bus by whoever builds the machine. Tests build a machine of their own (testing.hpp).
//
// Addresses here are physical: 0x00000000 main memory, 0x10000000 the second memory of the Wii, 0x0C000000 the registers of both consoles, 0x0D000000 those of the
// Wii. Everything runs on the thread of the guest, except where a header says otherwise.
#pragma once
#include <cstdint>
#include <functional>
#include <span>

namespace nue::legacy::dol {

class Device {
public:
    virtual ~Device() = default;
    // `offset` counts from the address it was attached at. `bytes` is 1, 2 or 4; values are native. A 32-bit access to 16-bit registers arrives as one call.
    virtual uint32_t read(uint32_t offset, uint32_t bytes) = 0;
    virtual void write(uint32_t offset, uint32_t value, uint32_t bytes) = 0;
};

// The cause bits of the processor interface (0x0C003000).
enum class Interrupt : uint32_t {
    Error = 0, Reset = 1, Disc = 2, Serial = 3, Expansion = 4, Streaming = 5, Dsp = 6, Memory = 7, Video = 8, Token = 9, Finish = 10, Command = 11, Debug = 12, HighSpeed = 13, Hollywood = 14,
};
class InterruptLines {
public:
    virtual ~InterruptLines() = default;
    virtual void set(Interrupt line, bool level) = 0;        // a level, as on the console: the device lowers it when its own status is acknowledged
};

// Time in ticks of the time base (bus clock / 4). It moves while the guest runs and while it waits; in tests, when the test says so.
class Clock {
public:
    using Event = uint64_t;                                  // 0: none
    virtual ~Clock() = default;
    virtual uint64_t now() const = 0;
    virtual uint64_t rate() const = 0;                       // ticks a second: 40,500,000 or 60,750,000
    virtual Event at(uint64_t time, std::function<void()> action) = 0;      // on the thread of the guest, at a safe point after `time`; in order of time
    virtual void cancel(Event event) = 0;
    Event after(uint64_t ticks, std::function<void()> action) { return at(now() + ticks, std::move(action)); }
    uint64_t microseconds(uint64_t us) const { return us * rate() / 1000000; }
};

class Memory {
public:
    virtual ~Memory() = default;
    // Host memory for a physical range, null when any of it is not RAM. The guest's bytes, big-endian. Bits 30 and 31 of the address are ignored: a pointer of the
    // game may be passed as it is.
    virtual uint8_t* at(uint32_t physical, uint32_t bytes) = 0;
    std::span<uint8_t> span(uint32_t physical, uint32_t bytes) { uint8_t* p = at(physical, bytes); return p ? std::span<uint8_t>(p, bytes) : std::span<uint8_t>(); }
};

struct Machine {                                             // what a device gets when it is made; all three outlive it
    InterruptLines& interrupts;
    Clock& clock;
    Memory& memory;
};

class Bus {
public:
    virtual ~Bus() = default;
    virtual void attach(uint32_t physical, uint32_t bytes, Device& device) = 0;      // the last one attached to an address wins
    virtual uint32_t read(uint32_t physical, uint32_t bytes) = 0;                    // an address without a device: 0, and a line in the log the first time
    virtual void write(uint32_t physical, uint32_t value, uint32_t bytes) = 0;
};

// Where the bytes go that the game writes to the write-gather pipe: 0x0C008000. The graphics module of the console takes them.
class PipeTarget {
public:
    virtual ~PipeTarget() = default;
    virtual void pipe(std::span<const uint8_t> bytes) = 0;
};

}  // namespace nue::legacy::dol
