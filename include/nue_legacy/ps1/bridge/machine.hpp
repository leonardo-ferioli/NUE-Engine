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

#include <cstdint>
#include <memory>
#include <string>
#include <unordered_set>
#include <vector>

namespace nue::legacy::ps1 {

// What the kernel answers. All are called on the guest's thread, with the registers as the program left them. What an exception does to them (status_pushed, the cause, EPC) and what its end undoes (status_popped) is
// the kernel's to do: in the context, in the control block that the program can look at, or nowhere. After each of these the machine looks at the status register again and takes a waiting interrupt as soon as
// that lets it through.
class KernelInterface {
public:
    virtual ~KernelInterface() = default;
    // An interrupt is wanted (I_STAT & I_MASK), enabled in the status register, and no exception is being handled. ctx.pc is where the program was. The kernel runs the guest's handlers with Machine::call or
    // by moving ctx, and leaves ctx.pc at the address to go on from: the same one, or another thread's.
    virtual void interrupt(Context& ctx, uint8_t* base) = 0;
    virtual void syscall(Context& ctx, uint8_t* base, uint32_t pc, uint32_t code) = 0;
    virtual void breakpoint(Context& ctx, uint8_t* base, uint32_t pc, uint32_t code) = 0;
    virtual void return_from_exception(Context& ctx) = 0;            // `rfe` in the guest's own handler: pop the status register's interrupt bits. One that leaves the register alone gets that from the machine
};

class Machine final : public mips::Host<Context>, public mips::Bus {
public:
    static std::unique_ptr<Machine> create(std::string* error);
    ~Machine() override;

    uint8_t* base() const { return memory_->base(); }
    ArenaMemory& arena() { return *memory_; }                        // committed: RAM, scratchpad, ROM, an empty expansion port. Addresses are physical
    mips::FunctionTable<Context>& functions() { return functions_; }
    mips::DeviceMap& devices() { return devices_; }                  // physical addresses
    Context& context() { return context_; }                          // the one processor's registers; the kernel swaps their contents for its threads
    void set_kernel(KernelInterface* kernel) { kernel_ = kernel; }
    void set_service(unsigned number, void* object) { services_[number] = object; }
    // The console's region, the last letter of the version text in its ROM: 'A' America, which it is at first, 'E' Europe, 'J' Japan. Programs look at it, some choose their picture's rate by it.
    void set_region(char letter);

    // Registers every section of the module at its own address, whatever is there. For code that arrives later: the sections of `module` are kept, and each one is registered when its bytes are in memory
    // (code_written finds them by address and hash).
    void add_code(const mips::CodeModule<Context>& module);
    void add_overlays(const mips::CodeModule<Context>& module);
    // Bytes at these physical addresses changed and will be run: the kernel's FlushCache, the end of a disc transfer, a call to an address with no code. Returns whether a known overlay was found there.
    // Functions whose bytes are no longer the ones they were made from are forgotten: a call to one arrives at `missing`, and does not run what is not there any more.
    // An overlay is looked for when its first or its last byte is in the range, so that a file that arrives sector by sector is hashed twice and not once a sector.
    bool code_written(uint32_t physical, uint32_t bytes);

    // Runs a guest function to its end, on the present stack (Env: o32).
    template <class R = void, class... A> R call(uint32_t address, A... arguments) { return mips::call_guest<Env, R>(context_, base(), address, arguments...); }
    // The slice is used up, or a host function waits: devices get their time, then an interrupt is delivered if one is wanted. `skip`: nothing else can run, go to the next event. An interrupt that can be taken
    // already comes before that. ctx.pc says afterwards where to go on.
    void poll(Context& ctx, bool skip = false);
    // An interrupt is pending, the status register lets it through (IEc and the line, bit 10) and no exception is being handled: the next poll delivers it.
    bool deliverable(const Context& ctx) const { return pending() && (ctx.cop0_status & (kStatusEnabled | kStatusLine)) == (kStatusEnabled | kStatusLine) && !in_exception_; }
    // True from the call of KernelInterface::interrupt until it returns. A kernel whose handler goes on with another thread before it returns says so: that thread can be interrupted.
    bool in_exception() const { return in_exception_; }
    void set_in_exception(bool on) { in_exception_ = on; if (deliverable(context_)) clock_.attention(); }

    // The interrupt controller (I_STAT, I_MASK), also as registers for the map: 0x1F801070 and 0x1F801074.
    uint32_t pending() const { return status_ & mask_; }
    uint32_t irq_status() const { return status_; }
    uint32_t irq_mask() const { return mask_; }
    void set_irq_mask(uint32_t mask) { mask_ = mask; if (pending()) clock_.attention(); }
    void acknowledge(uint32_t keep) { status_ &= keep; }             // a write to I_STAT: bits written as 0 are cleared

    // ---- mips::Bus
    void raise(unsigned line) override { status_ |= 1u << line; if (pending()) clock_.attention(); }          // taken at the next checkpoint, not at the next event
    mips::Clock& clock() override { return clock_; }
    uint8_t* memory(uint32_t physical, uint32_t bytes) override;     // the bytes that the program sees at this address: RAM and its three mirrors are not the same ones here (README)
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
    using Section = mips::CodeSection<Context>;
    // A section whose bytes were in memory when it was registered: a hash of each of its functions, to notice when they change. `whole`: none of them did.
    struct Seen { const Section* section; std::vector<uint64_t> functions; bool whole; };
    struct Controller;                                                // the machine's own registers as a Device: interrupts, bus configuration, cache control
    Machine();
    bool holds(const Section& section) const;                         // its bytes are in memory
    void remember(const Section& section);
    bool recognise(const Section& section);
    void forget_changed(uint32_t begin, uint32_t bytes);
    [[noreturn]] void stop(const Context& ctx) const;                 // `missing`, in words
    void let_through(const Context& ctx) { if (deliverable(ctx)) clock_.attention(); }
    bool first_time(uint64_t what) { return said_.insert(what).second; }        // for messages that are written once
    std::unique_ptr<ArenaMemory> memory_;
    mips::FunctionTable<Context> functions_{Memory::code_mask};
    mips::DeviceMap devices_;
    mips::Clock clock_;
    Context context_;
    KernelInterface* kernel_ = nullptr;
    void* services_[kServiceCount] = {};
    std::vector<const mips::CodeModule<Context>*> overlays_;
    std::vector<Seen> seen_;
    std::vector<uint8_t> isolated_;                                   // what the program writes over while the cache is isolated
    std::unique_ptr<Controller> controller_;
    std::unordered_set<uint64_t> said_;
    uint32_t debug_[16] = {};                                         // coprocessor 0's registers for debuggers: programs keep numbers in them
    uint32_t status_ = 0, mask_ = 0;
    bool in_exception_ = false;
};

}  // namespace nue::legacy::ps1
