// A Motorola 68000 that interprets: the sound processor of the Saturn, whose program is a file of the game. Any number of them; each has a bus of its own, and nothing is shared between them.
//
//   M68000 cpu(bus);
//   cpu.reset();                           stack pointer and start address from the first eight bytes
//   cpu.run(256);                          clocks; returns how many it took (an instruction is never cut)
//   cpu.set_interrupt(5);                  the level on its three lines, 0 none; answered through the automatic vectors
#pragma once

#include <cstdint>
#include <memory>

namespace nue::legacy::m68k {

class Bus {
public:
    virtual ~Bus() = default;
    // 24-bit addresses. A long word is two accesses, high half first, as on the chip; the low half is first where the chip does that: when it writes back what it read (add.l d0,(a0), clr.l (a0)) and when the
    // address register counts down (move.l d0,-(a0), movem.l, and the reads of addx.l -(a0),-(a1)). An access of 16 bits is never at an odd address: that is an address error, and the bus does not see it.
    virtual uint8_t read8(uint32_t address) = 0;
    virtual uint16_t read16(uint32_t address) = 0;
    virtual void write8(uint32_t address, uint8_t value) = 0;
    virtual void write16(uint32_t address, uint16_t value) = 0;
    virtual void reset_instruction() {}                            // RESET: what the board does with it. It may call reset(): the processor then starts again when the instruction is over
};

struct Registers { uint32_t d[8] = {}, a[8] = {}; uint32_t pc = 0; uint16_t sr = 0; uint32_t usp = 0, ssp = 0; };                 // a[7] is the stack pointer in use

// Stopped: `stop` waits for an interrupt. Halted: held until reset() or set_registers(), as before the first of them, and after an address error that could not be put on the stack.
enum class State { running, stopped, halted };

class M68000 {
public:
    explicit M68000(Bus& bus);
    ~M68000();
    M68000(const M68000&) = delete;
    M68000& operator=(const M68000&) = delete;
    void reset();                                                  // the data and address registers keep what they had. The 40 clocks that it takes are the first of the next run()
    int run(int clocks);                                           // a processor that is stopped or halted lets them pass
    void end_run();                                                // from a bus function: run() returns after this instruction
    int clocks() const;                                            // from a bus function: the clocks since run() began, with this access; otherwise what the last run() took
    void set_interrupt(unsigned level);                            // also from a bus function: looked at between two instructions. Level 7 is answered when it comes, whatever the mask is
    State state() const;
    // Not from a bus function. What is set goes on running; of the two stack pointers the one that sr selects is taken from a[7], the other from its own field.
    Registers registers() const;
    void set_registers(const Registers& registers);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace nue::legacy::m68k
