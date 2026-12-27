// A Motorola 68000 that interprets: the sound processor of the Saturn, whose program is a file of the game. Any number of them; each has a bus of its own.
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
    // 24-bit addresses. A long word is two accesses, high half first, as on the chip.
    virtual uint8_t read8(uint32_t address) = 0;
    virtual uint16_t read16(uint32_t address) = 0;
    virtual void write8(uint32_t address, uint8_t value) = 0;
    virtual void write16(uint32_t address, uint16_t value) = 0;
    virtual void reset_instruction() {}                            // RESET: what the board does with it
};

struct Registers { uint32_t d[8] = {}, a[8] = {}; uint32_t pc = 0; uint16_t sr = 0; uint32_t usp = 0, ssp = 0; };                 // a[7] is the stack pointer in use

class M68000 {
public:
    explicit M68000(Bus& bus);
    ~M68000();
    M68000(const M68000&) = delete;
    M68000& operator=(const M68000&) = delete;
    void reset();
    int run(int clocks);
    void end_run();                                                // from a bus function: run() returns after this instruction
    void set_interrupt(unsigned level);
    Registers registers() const;
    void set_registers(const Registers& registers);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace nue::legacy::m68k
