#include "nue_legacy/xbox/bridge/bridge.hpp"

#include <cstdio>
#include <fstream>

namespace nue::legacy::xbox {
namespace {
std::string hex(uint32_t v) {
    char text[16];
    std::snprintf(text, sizeof(text), "%08X", unsigned(v));
    return text;
}
}  // namespace

Bridge::Bridge(BridgeConfig config) : config_(std::move(config)) {
    if (!config_.clock) own_clock_ = std::make_unique<HostClock>();
    clock_ = config_.clock ? config_.clock : own_clock_.get();
    std::string error;
    memory_ = Memory::create(config_.ram_bytes, &error);
    if (!memory_) throw std::runtime_error(error);
    processor_ = std::make_unique<Processor>(*this, *clock_);
}
Bridge::~Bridge() = default;

void Bridge::log(const std::string& text) { if (config_.log) config_.log(text); }
void Bridge::log_once(uint32_t address, const std::string& text) { if (logged_.insert(address).second) log(text); }

uint64_t Bridge::ticks(uint64_t per_second) const {
    const uint64_t ns = clock_->now();
    return ns / 1'000'000'000 * per_second + ns % 1'000'000'000 * per_second / 1'000'000'000;
}

bool Bridge::load(std::span<const uint8_t> xbe, const x86::X86Module& module, std::string* error) {
    loader::Target target;
    target.base = memory_->base();
    target.map = [this](uint32_t address, uint32_t bytes) { return memory_->map(address, bytes); };
    target.resolve = [this](uint32_t ordinal) { return exports_.address(ordinal); };
    if (!loader::Image::load(xbe, target, image_, error)) return false;
    if (image_.code_hash() != module.code_hash) { if (error) *error = std::string(module.name) + " was recompiled from another executable than this one"; return false; }
    x86::x86_add_module(functions_, module);
    return true;
}
int Bridge::run() { return run_from(image_.xbe().entry); }
int Bridge::run_from(uint32_t address) {
    // As the kernel starts a title: 12 KiB of stack and no thread-local storage. The entry point creates the title's main thread and returns.
    if (!processor_->create({.stack_bytes = 12u << 10, .start_routine = address})) throw std::runtime_error("xbox: no memory for the first thread");
    return processor_->run();
}

// ---------------------------------------------------------------------------------------------------- the bus
void Bridge::attach(uint32_t base, uint32_t bytes, Device& device) { devices_.push_back({base, bytes, &device}); }
const Bridge::Attached* Bridge::device_at(uint32_t address) {
    for (const Attached& a : devices_) if (address - a.base < a.bytes) return &a;
    return nullptr;
}
uint32_t Bridge::read(x86::X86Context& ctx, uint32_t address, uint32_t bytes) {
    if (const Attached* a = device_at(address)) return a->device->read(address - a->base, bytes);
    log_once(address, "xbox: reads hardware that is not there: " + hex(address) + " (from " + hex(ctx.eip) + ")");
    return 0;
}
void Bridge::write(x86::X86Context& ctx, uint32_t address, uint32_t bytes, uint32_t value) {
    if (const Attached* a = device_at(address)) return a->device->write(address - a->base, bytes, value);
    log_once(address, "xbox: writes " + hex(value) + " to hardware that is not there: " + hex(address) + " (from " + hex(ctx.eip) + ")");
}
uint32_t Bridge::port_in(x86::X86Context&, uint32_t port, uint32_t) {
    if (port == 0x8008) return uint32_t(acpi());                                        // the power management timer
    log_once(port, "xbox: reads port " + hex(port));
    return 0;
}

// ---------------------------------------------------------------------------------------------------- what the processor cannot do alone
void Bridge::interrupts(x86::X86Context& ctx, bool enabled) { if (enabled) processor_->safe_point(ctx); }
void Bridge::interrupt(x86::X86Context& ctx, uint32_t address, uint32_t vector) {
    if (vector == 0x2D) {                                                               // the debugger's service: eax 1 prints the ANSI_STRING at ecx
        if (ctx.eax.u32 == 1 && memory_->mapped(ctx.ecx.u32, sizeof(AnsiString))) {
            const AnsiString s = *memory_->ptr<AnsiString>(ctx.ecx.u32);
            if (memory_->mapped(s.Buffer, s.Length)) log(std::string(memory_->ptr<char>(s.Buffer), s.Length));
        }
        return;
    }
    raise(ctx, address, vector == 3 ? uint32_t(x86::kStatusBreakpoint) : uint32_t(x86::kStatusPrivilegedInstruction));
}
void Bridge::raise(x86::X86Context& ctx, uint32_t address, uint32_t status) {
    if (on_exception) return on_exception(ctx, address, status);
    x86::Machine::raise(ctx, address, status);
}
void Bridge::unknown_call(x86::X86Context& ctx, uint32_t target) {
    const uint32_t from = *memory_->ptr<uint32_t>(ctx.esp.u32);
    const std::string name = exports_.describe(target);
    if (!name.empty()) throw x86::GuestFault(from, "xboxkrnl: " + name + " is not implemented (called from " + hex(from) + ")");
    if (!config_.seen.empty() && target - kImageBase < image_.xbe().image_size) std::ofstream(config_.seen, std::ios::app) << hex(target) << '\n';
    x86::Machine::unknown_call(ctx, target);
}
void Bridge::safepoint(x86::X86Context& ctx) { processor_->safe_point(ctx); }

}  // namespace nue::legacy::xbox
