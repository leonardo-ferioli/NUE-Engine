// The machine that a recompiled Saturn program runs in: memory, code, device map, clock, two processors in turns, the delivery of interrupts. It knows no device and no BIOS: those are given to it.
//
//   auto machine = Machine::create(&error);
//   machine->devices().add(0x05D00000, 0x18, vdp1, "VDP1");           each hardware module, at physical addresses
//   machine->set_onchip(0, master_chip);  machine->set_onchip(1, slave_chip);
//   machine->set_interrupts(&interrupts);                             saturn/system
//   machine->add_code(my_game_module);                                what nue_sh_recomp wrote; the first program is in memory already (saturn/loader)
//   machine->start(0x06004000, 0x06002000);
//   machine->run_until(...);
//
// The two processors run on one host thread. One runs until its turn is over (or it waits, or it calls the other one), its code returns from wherever it is (sh::park), and the other one goes on where it was. Nobody
// gets further ahead than `turn` cycles, so two runs with the same input are the same run.
#pragma once

#include "nue_legacy/guest_memory.hpp"
#include "nue_legacy/saturn/guest.hpp"
#include "nue_legacy/sh/catalogue.hpp"
#include "nue_legacy/sh/exceptions.hpp"
#include "nue_legacy/sh/interrupts.hpp"

#include <memory>
#include <string>

namespace nue::legacy::saturn {

class Machine final : public sh::Host, public Bus, public SlaveSwitch {
public:
    static std::unique_ptr<Machine> create(std::string* error);
    ~Machine() override;

    uint8_t* base() const { return memory_->base(); }
    ArenaMemory& arena() { return *memory_; }                        // committed: both work memories, where programs see them
    sh::FunctionTable& functions() { return functions_; }            // also for host functions at addresses inside the BIOS
    machine::DeviceMap& devices() { return devices_; }               // physical addresses
    void set_onchip(unsigned cpu, machine::Device& device) { onchip_[cpu] = &device; }            // 0xFFFFFE00 to 0xFFFFFFFF of that processor
    Context& context(unsigned cpu = 0) { return contexts_[cpu]; }
    void set_interrupts(sh::InterruptController* controller) { interrupts_ = controller; }
    void set_capture(InputCapture* capture) { capture_ = capture; }
    void set_service(unsigned number, void* object) { services_[number] = object; }
    void set_turn(uint32_t cycles) { turn_ = cycles; }

    // A handler that stands for a vector: when the vector table still points at `address`, `answer` runs instead of guest code. The BIOS's own routine for the SCU's interrupts is one (saturn/system).
    void set_host_function(uint32_t address, sh::Function* function) { functions_.set(address, function); }

    // Registers what is resident; the other sections are registered when their bytes arrive (CodeCatalogue): after a transfer into work memory, a cache purge, and at a call that finds nothing.
    void add_code(const sh::CodeModule& module);
    sh::CodeCatalogue& code() { return catalogue_; }

    // The master at `pc` with this stack, VBR 0x06000000, interrupts open; the slave off.
    void start(uint32_t pc, uint32_t stack);
    void set_slave_running(bool on) override;
    bool slave_running() const { return slave_on_; }
    // Runs both until this time (Bus::clock), or until stop() was called. False when it was stopped.
    bool run_until(uint64_t cycles);
    void stop() { stopped_ = true; contexts_[current_].yield_at = 0; }
    // A guest function to its end, on the present stack of the processor that runs: for tests and for host functions.
    template <class R = void, class... A> R call(uint32_t address, A... arguments) { return sh::call_guest<Env, R>(contexts_[current_], base(), address, arguments...); }

    // ---- Bus. Physical addresses; a line that becomes pending stops the program at its next checkpoint
    unsigned cpu() const override { return current_; }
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
    void trapa(Context& ctx, uint8_t* base, uint32_t pc, unsigned number) override;            // the guest's own handler, through its vector table
    uint64_t read(Context& ctx, uint32_t address, unsigned bytes) override;                     // the other views of memory, the cache areas, MINIT and SINIT, on-chip registers, then the map
    void write(Context& ctx, uint32_t address, uint64_t value, unsigned bytes) override;

private:
    Machine();
    std::unique_ptr<ArenaMemory> memory_;
    sh::FunctionTable functions_{Memory::code_mask};
    sh::CodeCatalogue catalogue_;
    machine::DeviceMap devices_;
    machine::Device* onchip_[2] = {};
    machine::Clock clock_;
    Context contexts_[2];
    sh::InterruptController* interrupts_ = nullptr;
    InputCapture* capture_ = nullptr;
    void* services_[kServiceCount] = {};
    alignas(16) uint8_t scratch_[2][0x1000] = {};
    uint32_t turn_ = 256;
    unsigned current_ = 0;
    bool slave_on_ = false, stopped_ = false;
};

}  // namespace nue::legacy::saturn
