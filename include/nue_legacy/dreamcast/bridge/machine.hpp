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
#pragma once

#include "nue_legacy/dreamcast/guest.hpp"
#include "nue_legacy/guest_memory.hpp"
#include "nue_legacy/sh/catalogue.hpp"
#include "nue_legacy/sh/exceptions.hpp"
#include "nue_legacy/sh/interrupts.hpp"

#include <memory>
#include <string>

namespace nue::legacy::dreamcast {

class Machine final : public sh::Host, public machine::Bus {
public:
    static std::unique_ptr<Machine> create(std::string* error);
    ~Machine() override;

    uint8_t* base() const { return memory_->base(); }
    ArenaMemory& arena() { return *memory_; }                        // committed: main memory at 0x8C000000
    sh::FunctionTable& functions() { return functions_; }            // also for host functions at the addresses that the ROM's vectors name
    machine::DeviceMap& devices() { return devices_; }               // physical addresses
    machine::DeviceMap& onchip() { return onchip_; }                 // 0xE4000000 and up, as programs write them
    Context& context() { return context_; }
    void set_interrupts(sh::InterruptController* controller) { interrupts_ = controller; }
    void set_service(unsigned number, void* object) { services_[number] = object; }
    // `trapa` and calls to nowhere: null, or a function that answers and returns true.
    using Answer = bool (*)(void* user, Context& ctx, uint8_t* base, uint32_t number);
    void set_trap(Answer answer, void* user) { trap_ = answer; trap_user_ = user; }

    // Registers what is resident; the other sections are registered when their bytes arrive (CodeCatalogue).
    void add_code(const sh::CodeModule& module);
    sh::CodeCatalogue& code() { return catalogue_; }

    // The processor as the boot ROM and the disc's own start-up code leave it (research/dreamcast.md 3.9), at `pc`.
    void start(uint32_t pc = kProgram);
    // Runs the program until this time (Bus::clock), or until stop() was called. False when it was stopped.
    bool run_until(uint64_t cycles);
    void stop() { stopped_ = true; context_.yield_at = 0; }          // the program asked to leave: back to the menu, a reset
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
    void wrote_code(uint32_t address, uint32_t bytes) override;

    // ---- sh::Host
    void run(Context& ctx, uint8_t* base, uint32_t until) override { functions_.run(ctx, base, until); }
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
    std::unique_ptr<ArenaMemory> memory_;
    sh::FunctionTable functions_{Memory::code_mask};
    sh::CodeCatalogue catalogue_;
    machine::DeviceMap devices_, onchip_;
    machine::Clock clock_;
    Context context_;
    sh::InterruptController* interrupts_ = nullptr;
    void* services_[kServiceCount] = {};
    Answer trap_ = nullptr;
    void* trap_user_ = nullptr;
    alignas(16) uint8_t scratch_[0x2000] = {};
    uint32_t ccr_ = 0;
    uint32_t queue_area_[2] = {0x10000000, 0x10000000};
    bool stopped_ = false;
};

}  // namespace nue::legacy::dreamcast
