// The processor of a GameCube or a Wii around recompiled code. The public half is nue_legacy/dol/bridge/guest.hpp; each file of machine/ has one of its subjects.
//
// What the package of the guest's threads builds on, at the end of the class:
//
//   Threads            its place here. The machine calls it around the handler of an interrupt, at loops, and before start() returns
//   take()             saves the interrupted code under the current OSContext, as OSSaveContext would (nue_legacy/ppc/resume.h), before the handler runs. So a scheduler
//                      that a handler wakes may load another thread, and the interrupted one comes back with ppc_resume like any other; so does a handler that ends in
//                      OSLoadContext(its own context), which the SDK's handler of the decrementer does
//   exception_left()   for OSLoadContext, before it goes to a context that was saved by OSSaveContext or to a new thread: the exception is over
#pragma once
#include "bus/bus_impl.hpp"
#include "machine/clock.hpp"
#include "machine/lines.hpp"
#include "machine/note.hpp"
#include "machine/ram.hpp"
#include "nue_legacy/dol/bridge/guest.hpp"
#include "nue_legacy/ppc/resume.h"

#include <array>
#include <atomic>
#include <csetjmp>
#include <memory>
#include <span>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

namespace nue::legacy::dol::bridge {

// Without one the guest has one thread, and its scheduler is not called.
class Threads {
public:
    virtual ~Threads() = default;
    virtual void lock(bool locked) = 0;             // around the handler of an interrupt: OSDisableScheduler and OSEnableScheduler, as the SDK's dispatcher does
    virtual void reschedule() = 0;                  // after it, with EE off: __OSReschedule. It returns when the interrupted code goes on, or never
    virtual void polled(bool took) = 0;             // at a loop edge, after the events and the interrupts; `took`: an exception was taken here
    virtual void leave() = 0;                       // the program is to end. Returns on the stack of start(); from another one it goes there and calls GuestImpl::jump_out
};

class GuestImpl final : public Guest {
public:
    GuestImpl(const GuestDesc& desc, std::unique_ptr<ArenaMemory> arena);
    static GuestImpl& of(ppc::PPCContext750& ctx) { return *static_cast<GuestImpl*>(ctx.host); }

    ppc::PPCContext750& context() override { return ctx_; }
    uint8_t* base() override { return base_; }
    ArenaMemory& arena() override { return *arena_; }
    ppc::PPCFunctionTable& functions() override { return functions_; }
    Bus& bus() override { return bus_; }
    Clock& clock() override { return *clock_; }
    InterruptLines& interrupts() override { return lines_; }
    Memory& memory() override { return ram_; }
    void set_pipe(PipeTarget* target) override { target_ = target; }
    uint32_t interrupt_cause() const override { return lines_.cause(); }
    void set_interrupt_mask(uint32_t mask) override { lines_.set_mask(mask); }

    void add_module(const ppc::PPCModule& module) override;
    void add_relocatable(const ppc::PPCModule& module, uint32_t id, std::span<const uint32_t> section_sizes, uint32_t bss_size) override;
    void replace(uint32_t address, ppc::PPCFunction750* function) override;
    bool bind_symbols(std::span<const Name> names, std::string* missing) override;

    void start(uint32_t entry) override;
    void stop() override;
    void wait() override;
    bool in_interrupt() const override { return frame_ != nullptr; }

    // ---- what the hooks of recompiled code come to
    uint64_t load(uint32_t address, uint32_t bytes);
    void store(uint32_t address, uint64_t value, uint32_t bytes);
    void pipe_full();
    uint32_t mfspr(uint32_t number);
    void mtspr(uint32_t number, uint32_t value);
    uint64_t timebase() { return clock_->read() + timebase_offset_; }
    void msr_changed();
    void rfi();
    void poll();
    void trapped(uint32_t address);

    // ---- for the guest's threads
    void set_threads(std::unique_ptr<Threads> threads) { threads_ = std::move(threads); }
    Threads* threads() { return threads_.get(); }
    const GuestDesc& desc() const { return desc_; }
    uint32_t word(uint32_t address) const { return ppc::from_be<uint32_t>(base_ + address); }
    void look_soon();                               // the next loop edge polls. From any thread
    void exception_left() { frame_ = nullptr; }
    [[noreturn]] void jump_out();                   // back into start(), which returns. On its stack only

private:
    struct Frame { Frame* below; uint32_t context; };                       // an exception that is being served, on the stack of the host
    struct Exception { uint32_t handler = 0, number = 0; bool interrupt = false; };

    // take.cpp, choose.cpp, os_context.cpp
    bool may_take() const;                                                  // EE is on, and the registers of the interrupted code would have a place of their own
    bool choose(Exception& next);                                           // the exception that is served next; false: none, or nobody handles it
    uint32_t raised(uint32_t cause);                                        // the SDK's numbers, highest bit first, asked of the devices' own registers
    bool deliver();                                                         // everything that may be taken now. true: something was
    void take(const Exception& next);
    void serve(const Exception& next, uint32_t context);
    void write_context(uint32_t context);
    void close_context(uint32_t context);
    void put_back(const ppc::PPCContext750& before);

    // timebase.cpp
    uint32_t decrementer() const { return uint32_t(decrementer_end_ - clock_->now()); }
    void set_decrementer(uint32_t value);
    void await_decrementer();
    void set_timebase(uint64_t value) { timebase_offset_ = value - clock_->now(); }

    void copy_locked_cache(uint32_t low);                                   // locked_cache.cpp
    void pipe_bytes(uint64_t value, uint32_t bytes);                        // pipe.cpp
    uint32_t thermometer(uint32_t threshold) const;                         // special.cpp
    ppc::PPCFunction750* own_function(uint32_t address) const;              // functions.cpp
    void refill();                                                          // run.cpp
    bool leaving() const { return running_ && stop_.load(std::memory_order_acquire); }
    [[noreturn]] void leave();

    GuestDesc desc_;
    std::unique_ptr<ArenaMemory> arena_;
    uint8_t* base_;
    ppc::PPCFunctionTable functions_;
    ppc::PPCHooks<ppc::PPCContext750> hooks_;
    ppc::PPCPipe pipe_;
    ppc::PPCContext750 ctx_;
    std::atomic<std::thread::id> thread_;                                   // of the guest

    Ram ram_;
    BusImpl bus_;
    std::unique_ptr<GuestClock> clock_;
    Lines lines_;
    PipeTarget* target_ = nullptr;
    std::unique_ptr<Threads> threads_;

    std::array<uint32_t, 1024> spr_{};
    uint64_t timebase_offset_ = 0, decrementer_end_ = ~uint64_t(0);         // the time at which the decrementer is 0, once in 2^32 ticks
    Clock::Event decrementer_event_ = 0;
    bool decrementer_passed_ = false;

    std::vector<const ppc::PPCModule*> modules_;
    std::unordered_map<uint32_t, ppc::PPCFunction750*> replaced_;

    Frame* frame_ = nullptr;
    std::jmp_buf leave_;
    bool running_ = false;
    std::atomic<bool> stop_{false};
    Seen addresses_, registers_, numbers_, traps_, contexts_;               // what the log has been told about
    bool told_pipe_ = false;
};

void set_hooks(ppc::PPCHooks<ppc::PPCContext750>& hooks);                   // hooks.cpp

}  // namespace nue::legacy::dol::bridge
