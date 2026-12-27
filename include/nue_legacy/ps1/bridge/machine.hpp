// The machine that a recompiled PlayStation program runs in: memory, code, device map, clock and the interrupt controller. It knows no device and no kernel: those are given to it.
//
//   auto machine = Machine::create(&error);
//   machine->devices().add(0x1F801810, 8, gpu, "GPU");              each hardware module
//   machine->set_kernel(&kernel);                                    ps1/system
//   machine->add_code(my_game_module);                               what nue_mips_recomp wrote; its bytes are in memory already (ps1/loader)
//   machine->call(0x80010000, 1, 0);                                 runs until the function returns
#pragma once

#include "nue_legacy/guest_memory.hpp"
#include "nue_legacy/mips/function_table.hpp"
#include "nue_legacy/ps1/ps1.hpp"

#include <memory>
#include <string>

namespace nue::legacy::ps1 {

// What the kernel answers. All are called on the guest's thread.
class KernelInterface {
public:
    virtual ~KernelInterface() = default;
    // An interrupt is wanted (I_STAT & I_MASK), enabled in the status register, and no exception is being handled. ctx.pc is where the program was. The kernel runs the guest's handlers with Machine::call or
    // by moving ctx, and leaves ctx.pc at the address to go on from: the same one, or another thread's.
    virtual void interrupt(Context& ctx, uint8_t* base) = 0;
    virtual void syscall(Context& ctx, uint8_t* base, uint32_t pc, uint32_t code) = 0;
    virtual void breakpoint(Context& ctx, uint8_t* base, uint32_t pc, uint32_t code) = 0;
    virtual void return_from_exception(Context& ctx) = 0;            // `rfe` in the guest's own handler: pop the status register's interrupt bits
};

class Machine final : public mips::Host<Context>, public mips::Bus {
public:
    static std::unique_ptr<Machine> create(std::string* error);
    ~Machine() override;

    uint8_t* base() const { return memory_->base(); }
    ArenaMemory& arena() { return *memory_; }                        // committed: RAM, scratchpad, a page of ROM. Addresses are physical
    mips::FunctionTable<Context>& functions() { return functions_; }
    mips::DeviceMap& devices() { return devices_; }                  // physical addresses
    Context& context() { return context_; }                          // the one processor's registers; the kernel swaps their contents for its threads
    void set_kernel(KernelInterface* kernel) { kernel_ = kernel; }
    void set_service(unsigned number, void* object) { services_[number] = object; }

    // Registers every section of the module at its own address. For code that arrives later: the sections of `module` are kept, and each one is registered when its bytes are in memory
    // (code_written finds them by address and hash).
    void add_code(const mips::CodeModule<Context>& module);
    void add_overlays(const mips::CodeModule<Context>& module);
    // Bytes at these physical addresses changed and will be run: the kernel's FlushCache, the end of a disc transfer, a call to an address with no code. Returns whether a known overlay was found there.
    bool code_written(uint32_t physical, uint32_t bytes);

    // Runs a guest function to its end, on the present stack (Env: o32).
    template <class R = void, class... A> R call(uint32_t address, A... arguments) { return mips::call_guest<Env, R>(context_, base(), address, arguments...); }
    // The slice is used up, or a host function waits: devices get their time, then an interrupt is delivered if one is wanted. `skip`: nothing else can run, go to the next event.
    void poll(Context& ctx, bool skip = false);

    // The interrupt controller (I_STAT, I_MASK), also as registers for the map: 0x1F801070 and 0x1F801074.
    uint32_t pending() const { return status_ & mask_; }
    uint32_t irq_status() const { return status_; }
    uint32_t irq_mask() const { return mask_; }
    void set_irq_mask(uint32_t mask) { mask_ = mask; if (pending()) clock_.attention(); }
    void acknowledge(uint32_t keep) { status_ &= keep; }             // a write to I_STAT: bits written as 0 are cleared

    // ---- mips::Bus
    void raise(unsigned line) override { status_ |= 1u << line; if (pending()) clock_.attention(); }          // taken at the next checkpoint, not at the next event
    mips::Clock& clock() override { return clock_; }
    uint8_t* memory(uint32_t physical, uint32_t bytes) override;
    void wrote_code(uint32_t physical, uint32_t bytes) override { code_written(physical, bytes); }

    // ---- mips::Host
    void run(Context& ctx, uint8_t* base, uint32_t until) override { functions_.run(ctx, base, until); }
    void missing(Context& ctx, uint8_t* base) override;               // a label inside a function (FunctionTable::enter), then an overlay that arrived at ctx.pc; then it stops
    void checkpoint(Context& ctx, uint8_t* base) override;
    void syscall(Context& ctx, uint8_t* base, uint32_t pc, uint32_t code) override;
    void breakpoint(Context& ctx, uint8_t* base, uint32_t pc, uint32_t code) override;
    uint64_t cop0_read(Context& ctx, unsigned reg) override;
    void cop0_write(Context& ctx, unsigned reg, uint64_t value) override;      // bit 16 of the status register (isolated cache): stores must not reach memory while it is set. Bits 0 and 10 may let a waiting interrupt through: Clock::attention
    void cop0(Context& ctx, uint8_t* base, uint32_t pc, uint32_t word) override;
    uint64_t device_read(Context& ctx, uint32_t address, unsigned bytes) override;
    void device_write(Context& ctx, uint32_t address, uint64_t value, unsigned bytes) override;

private:
    Machine();
    struct Controller;                                                // the interrupt controller as a Device
    std::unique_ptr<ArenaMemory> memory_;
    mips::FunctionTable<Context> functions_{Memory::code_mask};
    mips::DeviceMap devices_;
    mips::Clock clock_;
    Context context_;
    KernelInterface* kernel_ = nullptr;
    void* services_[kServiceCount] = {};
    std::vector<const mips::CodeModule<Context>*> overlays_;
    std::vector<uint8_t> isolated_;                                   // what the program writes over while the cache is isolated
    std::unique_ptr<Controller> controller_;
    uint32_t status_ = 0, mask_ = 0;
    bool in_exception_ = false;
};

}  // namespace nue::legacy::ps1
