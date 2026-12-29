// The machine that a recompiled Dreamcast program runs in: memory, code, device map, clock, the delivery of interrupts, and the parts of the address space that belong to the processor (store queues, cache as
// memory, on-chip registers). It knows no device and no boot ROM: those are given to it.
//
//   auto machine = Machine::create(&error);
//   machine->devices().add(0x005F8000, 0x2000, pvr, "PowerVR2");      each hardware module, at physical addresses
//   machine->onchip().add(0xFF000000, 0x01000000, chip, "SH7091");    registers above 0xE0000000, at the addresses programs use
//   machine->set_interrupts(&holly);                                  dreamcast/system
//   machine->add_code(my_game_module);                                what nue_sh_recomp wrote; the boot file is in memory already (dreamcast/loader)
//   machine->start(kProgram);
//   machine->run_until(machine->now() + kClock / 60);
//
// Everything happens on the host thread that calls run_until, devices and events too.
#pragma once

#include "nue_legacy/dreamcast/guest.hpp"
#include "nue_legacy/guest_memory.hpp"
#include "nue_legacy/sh/catalogue.hpp"
#include "nue_legacy/sh/exceptions.hpp"
#include "nue_legacy/sh/interrupts.hpp"

#include <cstdint>
#include <memory>
#include <string>

namespace nue::legacy::dreamcast {

namespace bridge { class CodeWatch; struct Reports; }

class Machine final : public sh::Host, public machine::Bus {
public:
    static std::unique_ptr<Machine> create(std::string* error);
    ~Machine() override;

    uint8_t* base() const { return memory_->base(); }
    ArenaMemory& arena() { return *memory_; }                        // committed: main memory at 0x8C000000. What it allocates is at 0xE4000000 and up, where the console has nothing; the program reaches it there
    sh::FunctionTable& functions() { return functions_; }            // also for host functions at the addresses that the ROM's vectors name
    machine::DeviceMap& devices() { return devices_; }               // physical addresses
    machine::DeviceMap& onchip() { return onchip_; }                 // 0xE4000000 and up, as programs write them
    Context& context() { return context_; }
    void set_interrupts(sh::InterruptController* controller) { interrupts_ = controller; }
    void set_service(unsigned number, void* object) { services_[number] = object; }
    // `trapa` and calls to nowhere: null, or a function that answers and returns true.
    using Answer = bool (*)(void* user, Context& ctx, uint8_t* base, uint32_t number);
    void set_trap(Answer answer, void* user) { trap_ = answer; trap_user_ = user; }
    // Asked last, with the address, before the program stops: a port that wants code interpreted that nobody translated calls sh::interp::fall_back in it. It runs from ctx.pc and leaves the address where the program goes
    // on there, in the guest's floating point mode.
    void set_missing(Answer answer, void* user) { nowhere_ = answer; nowhere_user_ = user; }

    // Registers what is resident; the other sections are registered when their bytes arrive (CodeCatalogue).
    void add_code(const sh::CodeModule& module);
    sh::CodeCatalogue& code() { return catalogue_; }
    // An emptied instruction cache does not say which code is new, and programs empty it often. All of memory is looked at for it at most once in this time; what a transfer or a cache instruction named, at once.
    void set_look_interval(uint64_t cycles);
    // How many different addresses that nobody answers are written to the log, each once.
    void set_report_limit(unsigned count);

    // The processor as the boot ROM and the disc's own start-up code leave it (research/dreamcast.md 3.9), at `pc`. Time goes on, memory and devices stay as they are. A host function that starts another program calls it
    // and returns sh::Jump.
    void start(uint32_t pc = kProgram);
    // Runs the program until this time (Bus::clock), or until stop() was called. False when it was stopped, or has returned from its first function; it stays so until start() or go_on(). The program is left at the first
    // place behind the time where it can be, a few cycles later: count frames from a time of your own, not from now().
    bool run_until(uint64_t cycles);
    void stop() { stopped_ = true; context_.yield_at = 0; }          // the program asked to leave: back to the menu, a reset
    bool stopped() const { return stopped_; }
    void go_on() { stopped_ = false; }                               // it was only halted
    // A guest function to its end, on the present stack: for tests and for host functions. Environment: Env or GccEnv.
    template <class Environment, class R = void, class... A> R call(uint32_t address, A... arguments) { return sh::call_guest<Environment, R>(context_, base(), address, arguments...); }

    // The cache control register (CCR) as far as memory cares: bit 0 on, bit 5 part of it is memory, bit 7 its bank is address bit 25. The on-chip registers (dreamcast/system) call it on a write.
    void cache_control(uint32_t ccr);
    void set_queue_target(unsigned queue, uint32_t qacr) { queue_area_[queue & 1] = (qacr & 0x1C) << 24; }                    // QACR0, QACR1

    // ---- machine::Bus. Physical addresses; a line that becomes pending stops the program at its next checkpoint
    void raise(unsigned line) override;
    void lower(unsigned line) override;
    machine::Clock& clock() override { return clock_; }
    uint64_t read(uint32_t address, unsigned bytes) override;
    void write(uint32_t address, uint64_t value, unsigned bytes) override;
    uint8_t* memory(uint32_t address, uint32_t bytes) override;
    void write_block(uint32_t address, const uint8_t* bytes, uint32_t count) override;          // memory, or DeviceMap::write_block
    void read_block(uint32_t address, uint8_t* bytes, uint32_t count) override;
    void wrote_code(uint32_t address, uint32_t bytes) override;       // all of main memory: the instruction cache was emptied, and nobody knows where the new code is

    // ---- sh::Host
    void run(Context& ctx, uint8_t* base, uint32_t until) override;   // a host function that waits, with ctx.pc at its own address, is called again after the next event
    void missing(Context& ctx, uint8_t* base) override;               // a label inside a function, then a section that arrived; then it stops with the address
    void checkpoint(Context& ctx, uint8_t* base) override;
    void sleep(Context& ctx, uint8_t* base) override;
    void trapa(Context& ctx, uint8_t* base, uint32_t pc, unsigned number) override;            // the port's answer, or the guest's handler, with TRA and EXPEVT written through onchip() first
    uint64_t read(Context& ctx, uint32_t address, unsigned bytes) override;
    void write(Context& ctx, uint32_t address, uint64_t value, unsigned bytes) override;
    void prefetch(Context& ctx, uint8_t* base, uint32_t address) override;      // sends a store queue: Device::write_block of 32 bytes, or a copy to memory
    void cache(Context& ctx, uint32_t address, sh::CacheOp op) override;

private:
    Machine();
    class Running;                                                    // run.cpp: from the start of run_until to its end
    // ---- run.cpp
    bool may_park(const Context& ctx) const { return running_ && ctx.nesting == 0; }
    bool over() const { return stopped_ || clock_.now() >= end_; }
    void look_at_clock(Context& ctx);                                 // events that are due; then the time at which the code comes back
    void settle(Context& ctx, uint8_t* base);                         // that, and the interrupts that are let in
    bool deliver(Context& ctx, uint8_t* base, const sh::Interrupt& interrupt);                // true: the handler came back to where the program was
    void doze(Context& ctx, uint8_t* base);                           // `sleep`
    void linger(Context& ctx, uint8_t* base);                         // a host function that waits
    void pass_time(Context& ctx, const char* what);
    sh::Interrupt pending(const Context& ctx) { return interrupts_ ? interrupts_->pending(ctx.cpu) : sh::Interrupt{}; }
    // ---- memory.cpp, chip.cpp
    uint8_t* cache_memory(uint32_t address, unsigned bytes);          // null: the cache is a cache
    uint64_t read_physical(uint32_t at, unsigned bytes);
    void write_physical(uint32_t at, uint64_t value, unsigned bytes);
    void put_block(uint32_t at, const uint8_t* bytes, uint32_t count);
    uint64_t read_chip(uint32_t address, unsigned bytes);
    void write_chip(uint32_t address, uint64_t value, unsigned bytes);
    void write_array(uint32_t address, uint32_t value);
    void unclaimed(uint32_t address, uint64_t value, unsigned bytes, bool write);
    // ---- code.cpp
    [[noreturn]] void nowhere(const Context& ctx);

    std::unique_ptr<ArenaMemory> memory_;
    sh::FunctionTable functions_{Memory::code_mask};
    sh::CodeCatalogue catalogue_;
    machine::DeviceMap devices_, onchip_;
    machine::Clock clock_;
    Context context_;
    sh::InterruptController* interrupts_ = nullptr;
    void* services_[kServiceCount] = {};
    Answer trap_ = nullptr, nowhere_ = nullptr;
    void* trap_user_ = nullptr;
    void* nowhere_user_ = nullptr;
    alignas(16) uint8_t scratch_[0x2000] = {};
    uint32_t ccr_ = 0;
    uint32_t queue_area_[2] = {0x10000000, 0x10000000};
    uint64_t end_ = UINT64_MAX;                                       // of the run
    uint64_t lively_ = 0;                                             // when something was last armed on the clock, for a program that nobody will wake
    const char* asker_ = "the program";                               // who made the access that is under way: for the log
    bool stopped_ = false, running_ = false;
    enum class Wait : uint8_t { none, sleep, host } wait_ = Wait::none;                       // in the middle of which the last run ended
    std::unique_ptr<bridge::Reports> reports_;
    std::unique_ptr<bridge::CodeWatch> watch_;                        // has an event on the clock: after it here, gone before it
};

}  // namespace nue::legacy::dreamcast
