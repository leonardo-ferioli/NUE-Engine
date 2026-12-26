// Between the recompiled code of an Xbox title and NUE: its memory, the kernel's import table, guest threads on one processor, interrupts, and the bus its chips
// are on. The kernel (system module) registers its functions here; a chip is a Device that the host program puts on the bus.
//
//   Bridge bridge({.clock = &clock, .log = log});
//   system::System kernel(bridge, config);                                          // provides the exports
//   gfx::Nv2a gpu(bridge, renderer);  bridge.attach(kGfxBase, kGfxSize, gpu);        // whichever chips the program wants
//   if (!bridge.load(xbe_bytes, game_module, &error)) ...                            // x86::X86Module, written by nue_x86_recomp
//   int code = bridge.run();                                                         // on a thread of its own when there is a window
#pragma once
#include "nue_legacy/x86/machine.hpp"
#include "nue_legacy/x86/module.h"
#include "nue_legacy/xbox/bridge/exports.hpp"
#include "nue_legacy/xbox/bridge/memory.hpp"
#include "nue_legacy/xbox/bridge/processor.hpp"
#include "nue_legacy/xbox/loader/xbe.hpp"

#include <set>

namespace nue::legacy::xbox {

namespace system { class Kernel; }

struct BridgeConfig {
    uint32_t ram_bytes = kRamRetail;                        // a host may give a title more than the console had
    Clock* clock = nullptr;                                 // null: the host's time
    std::function<void(const std::string&)> log = {};
    std::string seen = {};                                     // a file where addresses are noted that the title called and nobody knew: [main] seen of nue_x86_recomp
};

class Bridge final : public x86::Machine, public DeviceHost {
public:
    explicit Bridge(BridgeConfig config = {});              // throws std::runtime_error when the host refuses the memory
    ~Bridge() override;

    Memory& memory() { return *memory_; }
    Exports& exports() { return exports_; }
    Processor& processor() { return *processor_; }
    loader::Image& image() { return image_; }
    x86::FunctionTable& functions() { return functions_; }
    Clock& clock() { return *clock_; }
    static Bridge& of(x86::X86Context& ctx) { return static_cast<Bridge&>(*ctx.machine); }
    system::Kernel* kernel = nullptr;                       // set by the system module

    void attach(uint32_t base, uint32_t bytes, Device& device);     // the device must outlive the bridge's last run
    // The title's file, which must stay alive, and its recompiled code. False: the two do not belong together, or the file is damaged.
    bool load(std::span<const uint8_t> xbe, const x86::X86Module& module, std::string* error = nullptr);
    // Starts the title as the kernel does, with a first thread that calls the entry point, and runs until the title ends. The code of HalReturnToFirmware.
    int run();
    int run_from(uint32_t address);                          // the same from another function without arguments: tests

    // ---- time the game reads: all of it is the clock's
    uint64_t tsc() { return ticks(733'333'333); }
    uint64_t acpi() { return ticks(3'375'000); }            // KeQueryPerformanceCounter

    // ---- for the system module: exceptions the processor finds, and those the game raises. Null: they stop the title
    std::function<void(x86::X86Context& ctx, uint32_t address, uint32_t status)> on_exception;

    // ---- DeviceHost
    PhysicalMemory& ram() override { return memory_->physical(); }
    void set_line(Irq line, bool asserted) override { processor_->set_line(line, asserted); }
    uint64_t now() override { return clock_->now(); }
    void at(uint64_t time, std::function<void()> f) override { processor_->at(time, std::move(f)); }
    void log(const std::string& text) override;

    // ---- x86::Machine
    uint32_t read(x86::X86Context& ctx, uint32_t address, uint32_t bytes) override;
    void write(x86::X86Context& ctx, uint32_t address, uint32_t bytes, uint32_t value) override;
    uint32_t port_in(x86::X86Context& ctx, uint32_t port, uint32_t bytes) override;
    uint64_t rdtsc(x86::X86Context&) override { return tsc(); }
    void interrupts(x86::X86Context& ctx, bool enabled) override;
    void interrupt(x86::X86Context& ctx, uint32_t address, uint32_t vector) override;
    void raise(x86::X86Context& ctx, uint32_t address, uint32_t status) override;
    void unknown_call(x86::X86Context& ctx, uint32_t target) override;
    void safepoint(x86::X86Context& ctx) override;

private:
    struct Attached { uint32_t base, bytes; Device* device; };
    const Attached* device_at(uint32_t address);
    uint64_t ticks(uint64_t per_second) const;
    void log_once(uint32_t address, const std::string& text);

    BridgeConfig config_;
    std::unique_ptr<Clock> own_clock_;
    Clock* clock_;
    std::unique_ptr<Memory> memory_;
    x86::FunctionTable functions_;
    Exports exports_{functions_};
    std::unique_ptr<Processor> processor_;
    loader::Image image_;
    std::vector<Attached> devices_;
    std::set<uint32_t> logged_;
};

}  // namespace nue::legacy::xbox
