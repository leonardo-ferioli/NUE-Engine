// The two processors of a Nintendo DS over one set of memories, around recompiled code: two address maps, guest time shared between both, interrupts entered as the BIOS
// does it, threads that the game's own code switches, overlays that take each other's place.
//
// Each guest thread that the game switches to keeps a host stack of its own (arm/fiber.hpp). run() comes back when guest time is reached, from inside any loop of either
// program. Everything happens on the thread that calls run().
#pragma once
#include "nue_legacy/arm/a32/run.hpp"
#include "nue_legacy/nds/parts.hpp"

#include <memory>

namespace nue::legacy::nds {

class Machine;

// What the machine asks of everything that is not processor or plain memory. The system module implements it.
class Devices {
public:
    virtual ~Devices() = default;
    // Registers and holes. `address` is aligned, `bytes` is 1, 2 or 4.
    virtual uint32_t read(Machine& m, Processor p, uint32_t address, uint32_t bytes) = 0;
    virtual void write(Machine& m, Processor p, uint32_t address, uint32_t value, uint32_t bytes) = 0;
    virtual void bios(Machine& m, Processor p, uint32_t number) = 0;                        // swi
    virtual Cycle next(Cycle now) = 0;
    virtual void run(Machine& m, Cycle now) = 0;
    virtual uint32_t interrupts(Processor p) const = 0;                                     // IE & IF when IME is on, else 0
    virtual uint32_t requested(Processor p) const = 0;                                      // IE & IF: what wakes a halted processor
    virtual void wrote_video(Machine& m, uint32_t bank, uint32_t offset, uint32_t bytes) = 0;
};

struct Memories {
    uint8_t* main;                              // 4 MiB
    uint8_t *itcm, *dtcm;                       // 32, 16 KiB, of the ARM9 alone
    uint8_t *shared, *arm7;                     // 32, 64 KiB
    std::array<uint8_t*, kBanks> banks;
    uint8_t *palettes, *objects;                // 2, 2 KiB
};

struct MachineConfig {
    size_t main_stack_bytes = 8u << 20, thread_stack_bytes = 1u << 20;                      // of the host stacks
    uint32_t slice = 64;                        // how far one processor may run ahead of the other, in cycles
    bool one_processor = false;                 // the ARM7's program is not run: something else answers for it
};

class Machine {
public:
    static std::unique_ptr<Machine> create(const MachineConfig& config, Devices& devices);
    virtual ~Machine() = default;

    virtual arm::A32Context& cpu(Processor p) = 0;
    // Attach the program, its auto-load blocks and all overlays: the machine finds out by their bytes (A32Module::extents) which overlay's function an address has now.
    virtual void attach(const arm::A32Module& module) = 0;
    virtual arm::A32Code& code(Processor p) = 0;
    virtual Memories& memory() = 0;
    virtual uint8_t* host(Processor p, uint32_t address, uint32_t bytes, bool write) = 0;   // null: not plain memory, or not in one piece
    virtual uint32_t load(Processor p, uint32_t address, uint32_t bytes) = 0;
    virtual void store(Processor p, uint32_t address, uint32_t value, uint32_t bytes) = 0;
    // As a DMA channel sees the machine: without the two memories that only the ARM9 has.
    virtual uint32_t load_dma(Processor p, uint32_t address, uint32_t bytes) = 0;
    virtual void store_dma(Processor p, uint32_t address, uint32_t value, uint32_t bytes) = 0;

    // The maps. Every call takes effect with the next access.
    virtual void map_tcm(bool itcm_on, uint32_t itcm_size, bool dtcm_on, uint32_t dtcm_base, uint32_t dtcm_size) = 0;
    virtual void map_shared(uint32_t wramcnt) = 0;                                          // 0 to 3
    virtual void map_banks(const std::array<uint8_t, kBanks>& registers) = 0;

    virtual void start(Processor p, uint32_t entry, uint32_t sp, uint32_t irq_sp, uint32_t supervisor_sp) = 0;
    virtual void run(Cycle until) = 0;
    virtual Cycle now() const = 0;
    virtual void spend(Processor p, uint32_t cycles) = 0;
    virtual void halt(Processor p) = 0;         // from inside a BIOS call or a coprocessor write: until requested(p) != 0
    virtual void reconsider(Processor p) = 0;   // an event or an interrupt became due earlier than next() said
    virtual Processor running() const = 0;
};

}  // namespace nue::legacy::nds
