// The processor and the memories of a Game Boy Advance around recompiled code: who is at which address, guest time, entering the guest for an interrupt.
//
// The guest runs on a fiber of its own, so that the program outside sees a machine that runs for a while and stops: run() comes back when guest time is reached, from
// inside any loop of the game. Everything happens on the thread that calls run().
#pragma once
#include "nue_legacy/arm/a32/run.hpp"
#include "nue_legacy/gba/parts.hpp"

#include <memory>

namespace nue::legacy::gba {

class Machine;

// What the machine asks of everything that is not processor or plain memory. The system module implements it (console.hpp).
class Devices {
public:
    virtual ~Devices() = default;
    // Registers (0x04......), the backup memory (0x0E......), an EEPROM (0x0D......), a cartridge's pins, and reads of nothing. `address` is canonical and aligned;
    // `bytes` is 1, 2 or 4.
    virtual uint32_t read(Machine& m, uint32_t address, uint32_t bytes) = 0;
    virtual void write(Machine& m, uint32_t address, uint32_t value, uint32_t bytes) = 0;
    virtual void bios(Machine& m, uint32_t number) = 0;                                     // swi. Arguments and results in m.cpu().r
    virtual Cycle next(Cycle now) = 0;                                                      // when something happens next, whatever it is
    virtual void run(Machine& m, Cycle now) = 0;                                            // everything that is due by now, in its order
    virtual uint16_t interrupts() const = 0;                                                // IE & IF when IME is on, else 0
    virtual uint16_t requested() const = 0;                                                 // IE & IF whatever IME says: what wakes a halted processor
};

struct Memories {
    uint8_t *external, *internal, *video, *palette, *objects;                               // 256, 32, 96, 1, 1 KiB
    std::span<const uint8_t> rom;
};

struct MachineConfig {
    std::span<const uint8_t> rom;               // stays where it is while the machine exists
    bool multiboot = false;
    size_t stack_bytes = 8u << 20;              // of the guest's fiber: recompiled calls are host calls
};

class Machine {
public:
    static std::unique_ptr<Machine> create(const MachineConfig& config, Devices& devices);
    virtual ~Machine() = default;

    virtual arm::A32Context& cpu() = 0;
    virtual arm::A32Code& code() = 0;           // attach the modules before start()
    virtual Memories& memory() = 0;
    // A canonical address and `bytes` that lie together in one memory, or null. For DMA and BIOS calls; registers are not memory.
    virtual uint8_t* host(uint32_t address, uint32_t bytes, bool write) = 0;
    // Loads and stores as the processor makes them, registers and byte rules included.
    virtual uint32_t load(uint32_t address, uint32_t bytes) = 0;
    virtual void store(uint32_t address, uint32_t value, uint32_t bytes) = 0;

    virtual void start() = 0;                   // the state that the BIOS leaves; the guest begins with the next run()
    virtual void run(Cycle until) = 0;          // from outside the guest
    virtual bool ended() const = 0;             // the guest stopped for good
    virtual Cycle now() const = 0;              // with what the block that is running has spent
    virtual void spend(uint32_t cycles) = 0;    // time that a device took from the processor (DMA)

    // From inside a device or a BIOS call:
    virtual void halt(uint16_t wake) = 0;       // time jumps from event to event until (requested() & wake) != 0, and interrupts are delivered on the way; 0: any
    virtual void reconsider() = 0;              // an event or an interrupt became due earlier than next() said
    virtual uint32_t open_bus() const = 0;      // what a read of nothing gives here

    // The BIOS's last instruction, as games can see it: 0xE129F000 after the start, 0xE3A02004 after a call, 0xE25EF004 in an interrupt, 0xE55EC002 after one.
    uint32_t bios_word = 0xE129F000;
};

}  // namespace nue::legacy::gba
