// The processor of the Game Boy and the Game Boy Color (Sharp SM83) as recompiled code, the interpreter and the console see it: registers, time, and the bus through which everything outside of it is reached.
//
// This processor is not like the ones of later consoles, and its code is not translated into functions that call each other. ROM is banked, so an address alone says nothing about which code is there; the stack
// is data; the hardware is timed by the processor's own cycles. So a generated function is a run of instructions of one bank that can be entered at any of them, it leaves whenever control goes somewhere else,
// and one loop (run.hpp) finds what comes next. Between any two instructions the whole state is in this structure.
#pragma once

#include <cstdint>

namespace nue::legacy::sm83 {

struct Context;
struct Program;                                                    // program.hpp
using Function = void(Context& c);

// What the console gives. Two machines in one process are two contexts with a bus each: there are no globals.
struct Bus {
    // 4 KiB each, by address >> 12. Null: the access goes through the functions below. The console points them somewhere else when a bank register changes, and calls attention(). Pages 0 to 7 are never written
    // directly: a write there is a command to the cartridge. Page 15 is always null (end of the echo, object memory, registers, high memory).
    const uint8_t* read_page[16] = {};
    uint8_t* write_page[16] = {};
    uint8_t (*read)(Context& c, uint16_t address) = nullptr;                      // at the time c.now: the hardware is brought up to it by whoever answers
    void (*write)(Context& c, uint16_t address, uint8_t value) = nullptr;
    uint8_t (*peek)(const Context& c, uint16_t address) = nullptr;                // the byte without effects, for comparisons of code in memory, traces and tests
    // Brings the hardware up to c.now, sets the bits of c.iflag it finds, and returns the next time at which it can raise a request or change a page by itself. May be called at any time and any number of times;
    // twice at the same time changes nothing. Too early an answer costs nothing, too late a one loses an interrupt.
    uint64_t (*sync)(Context& c) = nullptr;
    void (*stop)(Context& c) = nullptr;                                           // STOP: c.pc is past its two bytes
    void* user = nullptr;                                                         // the machine
};

// What the loop spends time on by itself. All other time is translated code's.
enum class Spent : uint8_t { interpreting, asleep, interrupt };

// Told before each instruction that the interpreter runs because there is no translation of it, and, if it wants to know, of the time that the loop has spent (trace.hpp).
struct Observer {
    void (*interpreting)(void* user, const Context& c) = nullptr;
    void* user = nullptr;
    void (*spent)(void* user, const Context& c, Spent what, uint64_t ticks) = nullptr;          // afterwards: c.now is the end of it
};

struct Context {
    uint8_t a = 0, f = 0, b = 0, c = 0, d = 0, e = 0, h = 0, l = 0;               // f: Z 80, N 40, H 20, C 10; the low half is always 0
    uint16_t sp = 0, pc = 0;
    uint8_t ime = 0;                                                              // interrupts are taken: 0 or 1
    uint8_t ei_delay = 0;                                                         // EI was the last instruction: ime becomes 1 after the next one
    uint8_t halted = 0;                                                           // 1: HALT has just run and the loop decides what it does; 2: asleep
    uint8_t stopped = 0;                                                          // the console sets and clears it
    uint8_t halt_bug = 0;                                                         // the next opcode is read without moving pc
    uint8_t locked = 0;                                                           // an opcode that does not exist was run: only a reset helps
    uint8_t ie = 0, iflag = 0;                                                    // enabled and requested interrupts. The console shows them at FFFF and FF0F
    uint8_t mcycle = 8;                                                           // ticks of a machine cycle: 8, or 4 at the Color's double speed
    uint16_t rom_bank[2] = {0, 1};                                                // the bank shown at 0000 and at 4000, within the number of banks: which code is there
    uint16_t wram_bank = 1;                                                       // the bank shown at D000
    uint64_t now = 0;                                                             // time since power on, in ticks of 2^23 Hz: a dot of the picture is always 2
    uint64_t deadline = 0;                                                        // generated code goes back to the loop at the first instruction that begins at or after this time
    const Program* program = nullptr;
    const Observer* observer = nullptr;
    Bus bus;
};

inline constexpr uint64_t kTicksPerSecond = 1u << 23;
inline constexpr uint8_t kZ = 0x80, kN = 0x40, kH = 0x20, kC = 0x10;

inline void tick(Context& c, unsigned machine_cycles) { c.now += uint64_t(machine_cycles) * c.mcycle; }
// Whoever changes something that the processor decides on (ie, iflag, ime, a bank that is shown, a page, the speed) calls this: the running code comes back before its next instruction.
inline void attention(Context& c) { c.deadline = 0; }

// One access is one machine cycle, and it belongs to the start of it: first the access, then the time.
inline uint8_t read(Context& c, uint16_t address) {
    const uint8_t* page = c.bus.read_page[address >> 12];
    const uint8_t v = page ? page[address & 0xFFF] : c.bus.read(c, address);
    tick(c, 1);
    return v;
}
inline void write(Context& c, uint16_t address, uint8_t value) {
    uint8_t* page = c.bus.write_page[address >> 12];
    if (page) page[address & 0xFFF] = value;
    else c.bus.write(c, address, value);
    tick(c, 1);
}
inline uint8_t peek(const Context& c, uint16_t address) {
    const uint8_t* page = c.bus.read_page[address >> 12];
    return page ? page[address & 0xFFF] : c.bus.peek(c, address);
}

inline uint16_t bc(const Context& c) { return uint16_t(c.b << 8 | c.c); }
inline uint16_t de(const Context& c) { return uint16_t(c.d << 8 | c.e); }
inline uint16_t hl(const Context& c) { return uint16_t(c.h << 8 | c.l); }
inline void set_bc(Context& c, unsigned v) { c.b = uint8_t(v >> 8); c.c = uint8_t(v); }
inline void set_de(Context& c, unsigned v) { c.d = uint8_t(v >> 8); c.e = uint8_t(v); }
inline void set_hl(Context& c, unsigned v) { c.h = uint8_t(v >> 8); c.l = uint8_t(v); }

}  // namespace nue::legacy::sm83
