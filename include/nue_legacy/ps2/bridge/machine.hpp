// The two processors of the PlayStation 2 as recompiled code sees them: memory, code, device registers, interrupt delivery, one guest thread at a time on each. Neither knows a kernel or a device: those are
// given to it. Both share one Clock, in EE cycles, and one host thread, which keeps two runs of a program the same: the IOP's kernel (ps2/iop) takes a turn from an Event on the clock, runs its threads for the
// cycles it was given (IopMachine::slice, which the IOP's code counts down instead of the clock's), and gives the host thread back to the EE's strand.
#pragma once

#include "nue_legacy/guest_memory.hpp"
#include "nue_legacy/mips/function_table.hpp"
#include "nue_legacy/mips/strand.hpp"
#include "nue_legacy/ps2/ps2.hpp"

#include <functional>
#include <memory>
#include <string>

namespace nue::legacy::ps2 {

// What a processor's kernel answers. Called on a guest thread of that processor.
template <class Context> class KernelInterface {
public:
    virtual ~KernelInterface() = default;
    virtual void syscall(Context& ctx, uint8_t* base, uint32_t pc, uint32_t code) = 0;
    // The slice is used up, or an interrupt was raised while they are enabled: run the handlers (guest functions, with Machine::call on a stack of the kernel's) and switch threads if a better one is ready.
    virtual void attention(Context& ctx, uint8_t* base) = 0;
    virtual void enable_interrupts(Context& ctx, bool on) = 0;                       // ei, di, and writes of the status register
};

class EeMachine final : public mips::Host<EeContext>, public mips::Bus {
public:
    static std::unique_ptr<EeMachine> create(mips::Clock& clock, std::string* error);
    ~EeMachine() override;

    uint8_t* base() const { return memory_->base(); }
    ArenaMemory& arena() { return *memory_; }                        // committed: main memory, scratchpad, the vector units' memories (0x11000000), a window on the IOP's (0x1C000000 is folded by the devices)
    mips::FunctionTable<EeContext>& functions() { return functions_; }
    mips::DeviceMap& devices() { return devices_; }                  // physical addresses: 0x1000xxxx, 0x1200xxxx
    void set_kernel(KernelInterface<EeContext>* kernel) { kernel_ = kernel; }
    // Vector unit 0, for vcallms, the interlocks and the control registers with effects (ps2/vu). `what`, `reg` and `value` are Host::cop2's.
    void set_vu0(std::function<uint64_t(EeContext& ctx, Cop2 what, uint32_t reg, uint64_t value)> vu0) { vu0_ = std::move(vu0); }
    void set_service(unsigned number, void* object) { services_[number] = object; }
    // A context for a new guest thread, attached to this machine's code, clock and services, with the state the kernel gives a thread (vf0, control registers).
    void prepare(EeContext& ctx) const;

    void add_code(const mips::CodeModule<EeContext>& module);        // its bytes are in memory (ps2/loader)
    void remove_code(uint32_t address, uint32_t bytes) { functions_.remove(address, bytes); }
    template <class R = void, class... A> R call(EeContext& ctx, uint32_t address, A... arguments) { return mips::call_guest<EeEnv, R>(ctx, base(), address, arguments...); }

    // ---- mips::Bus: INTC lines. The registers I_STAT and I_MASK are the machine's (0x1000F000, 0x1000F010)
    void raise(unsigned line) override { status_ |= 1u << line; if (pending()) want_attention(); }
    mips::Clock& clock() override { return clock_; }
    uint8_t* memory(uint32_t physical, uint32_t bytes) override;     // main memory; with bit 31 or at 0x70000000 the scratchpad
    uint32_t pending() const { return status_ & mask_; }
    uint32_t irq_status() const { return status_; }
    uint32_t irq_mask() const { return mask_; }
    void set_irq_mask(uint32_t mask) { mask_ = mask; if (pending()) want_attention(); }
    void clear_irq(uint32_t bits) { status_ &= ~bits; }
    // Something changed that the kernel must look at soon: the running code reaches its next checkpoint at once.
    void want_attention() { wanted_ = true; clock_.attention(); }

    // ---- mips::Host
    void run(EeContext& ctx, uint8_t* base, uint32_t until) override { functions_.run(ctx, base, until); }
    void missing(EeContext& ctx, uint8_t* base) override;            // a label inside a function (FunctionTable::enter); otherwise it stops with the address and where it came from
    void checkpoint(EeContext& ctx, uint8_t* base) override;
    void syscall(EeContext& ctx, uint8_t* base, uint32_t pc, uint32_t code) override;
    void breakpoint(EeContext& ctx, uint8_t* base, uint32_t pc, uint32_t code) override;
    uint64_t cop0_read(EeContext& ctx, unsigned reg) override;       // 9 Count: the clock; 12 Status; 15 PRId = 0x2E20
    void cop0_write(EeContext& ctx, unsigned reg, uint64_t value) override;
    void cop0(EeContext& ctx, uint8_t* base, uint32_t pc, uint32_t word) override;           // ei 0x42000038, di 0x42000039
    uint64_t cop2(EeContext& ctx, uint8_t* base, uint32_t pc, Cop2 what, uint32_t reg, uint64_t value) override;
    uint64_t device_read(EeContext& ctx, uint32_t address, unsigned bytes) override;
    void device_write(EeContext& ctx, uint32_t address, uint64_t value, unsigned bytes) override;
    mips::Reg128 device_read128(EeContext& ctx, uint32_t address) override;
    void device_write128(EeContext& ctx, uint32_t address, const mips::Reg128& value) override;

private:
    explicit EeMachine(mips::Clock& clock);
    struct Controller;
    mips::Clock& clock_;
    std::unique_ptr<ArenaMemory> memory_;
    mips::FunctionTable<EeContext> functions_{EeMemory::code_mask};
    mips::DeviceMap devices_;
    KernelInterface<EeContext>* kernel_ = nullptr;
    std::function<uint64_t(EeContext&, Cop2, uint32_t, uint64_t)> vu0_;
    void* services_[kEeServiceCount] = {};
    std::unique_ptr<Controller> controller_;
    uint32_t status_ = 0, mask_ = 0;
    bool wanted_ = false;
};

class IopMachine final : public mips::Host<IopContext>, public mips::Bus {
public:
    static std::unique_ptr<IopMachine> create(mips::Clock& clock, std::string* error);
    ~IopMachine() override;

    uint8_t* base() const { return memory_->base(); }                // 2 MiB
    mips::FunctionTable<IopContext>& functions() { return functions_; }
    mips::DeviceMap& devices() { return devices_; }
    mips::Slice& slice() { return slice_; }                          // of this turn, in IOP cycles: `end` less `left` is the IOP's time now. ctx.slice of every IOP thread points here
    // The running IOP thread comes to its next checkpoint at once: an interrupt was raised, a better thread is ready. The kernel, which knows where the turn ends, opens the rest of it afterwards.
    void want_attention() { slice_.end = uint64_t(int64_t(slice_.end) - slice_.left); slice_.left = 0; }
    void set_kernel(KernelInterface<IopContext>* kernel) { kernel_ = kernel; }
    void set_service(unsigned number, void* object) { services_[number] = object; }
    void prepare(IopContext& ctx) const;
    // Finds the host function of an import by ImportStub::library and id (the ordinal). Null: the stub stops with library, ordinal and name when it is called. The IOP's kernel gives one that knows the layer's
    // libraries and what the guest's modules registered.
    using Resolver = std::function<mips::Function<IopContext>*(const mips::ImportStub& stub)>;
    // A recompiled module (IRX), at the address it was relocated to for the recompiler; its bytes are in memory.
    void add_code(const mips::CodeModule<IopContext>& module, const Resolver& resolve = {});
    void remove_code(uint32_t address, uint32_t bytes) { functions_.remove(address, bytes); }
    template <class R = void, class... A> R call(IopContext& ctx, uint32_t address, A... arguments) { return mips::call_guest<IopEnv, R>(ctx, base(), address, arguments...); }

    void raise(unsigned line) override { status_ |= 1u << line; if (pending()) want_attention(); }
    mips::Clock& clock() override { return clock_; }
    uint8_t* memory(uint32_t physical, uint32_t bytes) override;
    uint32_t pending() const { return master_ ? status_ & mask_ : 0; }
    uint32_t irq_mask() const { return mask_; }
    void set_irq_mask(uint32_t mask) { mask_ = mask; if (pending()) want_attention(); }
    void clear_irq(uint32_t bits) { status_ &= ~bits; }

    void run(IopContext& ctx, uint8_t* base, uint32_t until) override { functions_.run(ctx, base, until); }
    void missing(IopContext& ctx, uint8_t* base) override;           // the same; a stub that nobody bound stops with library, ordinal and name
    void checkpoint(IopContext& ctx, uint8_t* base) override;
    void syscall(IopContext& ctx, uint8_t* base, uint32_t pc, uint32_t code) override;
    void breakpoint(IopContext& ctx, uint8_t* base, uint32_t pc, uint32_t code) override;
    uint64_t cop0_read(IopContext& ctx, unsigned reg) override;
    void cop0_write(IopContext& ctx, unsigned reg, uint64_t value) override;
    void cop0(IopContext& ctx, uint8_t* base, uint32_t pc, uint32_t word) override;
    uint64_t device_read(IopContext& ctx, uint32_t address, unsigned bytes) override;
    void device_write(IopContext& ctx, uint32_t address, uint64_t value, unsigned bytes) override;

private:
    explicit IopMachine(mips::Clock& clock);
    struct Controller;                                               // I_STAT, I_MASK, I_CTRL at 0x1F801070
    mips::Clock& clock_;
    std::unique_ptr<ArenaMemory> memory_;
    mips::FunctionTable<IopContext> functions_{IopMemory::code_mask};
    mips::DeviceMap devices_;
    KernelInterface<IopContext>* kernel_ = nullptr;
    void* services_[kIopServiceCount] = {};
    std::unique_ptr<Controller> controller_;
    mips::Slice slice_;
    uint32_t status_ = 0, mask_ = 0;
    bool master_ = true;
};

}  // namespace nue::legacy::ps2
