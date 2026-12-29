// The processor of a GameCube or a Wii around recompiled code: memory with its second views, the bus, interrupts, the clock, the game's own threads.
//
// The game contains its operating system, and it runs recompiled like the rest. What cannot work as recompiled code is a change of context: OSSaveContext returns
// twice and OSLoadContext never returns. Those few functions are replaced by name (`replace`), each guest thread gets a host stack (ppc::HostFiber), and the
// scheduler, the mutexes and the message queues of the game go on as they are. Everything runs on one host thread, as the console has one processor.
//
//   Interrupts are taken where recompiled code allows it: at mtmsr that sets EE, at backward branches (PPC_LOOP) and in wait(). The guest calls the handlers that the
//   game registered in the table at 0x80003040, on the running stack, with EE off, and then lets the game's scheduler choose a thread.
#pragma once
#include "nue_legacy/dol/bridge/bus.hpp"
#include "nue_legacy/guest_memory.hpp"
#include "nue_legacy/ppc/abi_750.hpp"
#include "nue_legacy/ppc/module.h"

#include <memory>
#include <span>
#include <string>

namespace nue::legacy::dol {

struct GuestDesc {
    bool wii = false;                               // the second memory, 729 MHz, the registers at 0x0D000000
    uint32_t memory1 = 24u << 20, memory2 = 64u << 20;
    uint64_t bus_clock = 162000000;                 // 243,000,000 on the Wii; the time base runs at a quarter of it
    bool real_time = true;                          // false: the clock moves only with the work of the guest and in wait(), for tests
    uint32_t loop_budget = 1024;                    // backward branches between two looks at the interrupts
    size_t fiber_stack = 4u << 20;
};

class Guest {
public:
    static std::unique_ptr<Guest> create(const GuestDesc& desc, std::string* error);
    virtual ~Guest() = default;

    virtual ppc::PPCContext750& context() = 0;
    virtual uint8_t* base() = 0;                    // host address of guest address 0: 0x80000000 + n is main memory. The views at 0xC0000000 exist for the guest only
    virtual ArenaMemory& arena() = 0;
    virtual ppc::PPCFunctionTable& functions() = 0;
    virtual Bus& bus() = 0;
    virtual Clock& clock() = 0;                     // now(), at() and cancel() from any thread; the actions run on the guest's
    virtual InterruptLines& interrupts() = 0;       // the lines of the processor interface; its registers are in dol/system. From any thread, too
    virtual Memory& memory() = 0;
    Machine machine() { return {interrupts(), clock(), memory()}; }
    virtual void set_pipe(PipeTarget* target) = 0;
    virtual uint32_t interrupt_cause() const = 0;   // what the lines say, for PI's register
    virtual void set_interrupt_mask(uint32_t mask) = 0;

    // ---- code
    virtual void add_module(const ppc::PPCModule& module) = 0;                         // the program: fixed addresses
    // A relocatable module: the bridge finds it when the game has linked it, by watching the list at 0x800030C8, and takes it out when it is unlinked.
    virtual void add_relocatable(const ppc::PPCModule& module, uint32_t id, std::span<const uint32_t> section_sizes, uint32_t bss_size) = 0;

    // ---- functions of the game's SDK that the host answers, by name; `address` comes from the port's symbols. The bridge's own set (contexts, longjmp, the panic
    // and report functions) is added by bind_symbols. false: nobody knows that name
    virtual void replace(uint32_t address, ppc::PPCFunction750* function) = 0;
    struct Name { const char* name; uint32_t address; };
    virtual bool bind_symbols(std::span<const Name> names, std::string* missing) = 0;  // `missing`: the ones without which threads cannot run

    // ---- running
    virtual void start(uint32_t entry) = 0;                                            // runs the program from `entry` until stop() or its end
    virtual void stop() = 0;                                                           // from any thread
    virtual void wait() = 0;                                                           // nothing to do for the guest: sleeps until the next event or interrupt
    virtual bool in_interrupt() const = 0;
};

// The machine that a host function was called from: replacements get the context and nothing else.
Guest& guest_of(ppc::PPCContext750& ctx);

// SDK functions a module answers in place of the game's (an optional shortcut, never a need): the module lists them, the port decides.
struct Replacement { const char* name; ppc::PPCFunction750* function; };

}  // namespace nue::legacy::dol
