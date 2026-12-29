// The machine: its memory, its clock and the way to the kernel. The rest of the class is beside this file: controller.cpp (its registers), coprocessor.cpp (status register, isolated cache), overlays.cpp (which
// code is in memory).
#include "nue_legacy/ps1/bridge/machine.hpp"

#include "controller.hpp"
#include "rom.hpp"

#include "nue/core.h"

#include <cstring>

namespace nue::legacy::ps1 {

namespace {
constexpr uint32_t kArenaBytes = 0x20000000;                                 // everything that three address bits do not say
constexpr uint32_t kRamView = 0x800000;                                      // 2 MiB four times. An access to the other three must not fault; that they are not the same bytes is in the README
constexpr uint32_t kPort1 = 0x1F000000, kPort1Bytes = 0x80000;               // the expansion port, where programs look for a cartridge: nothing in it, so every byte reads as 0xFF
constexpr uint32_t kFirstStack = 0x801FFF00;                                 // the kernel's default
}  // namespace

Machine::Machine() : controller_(std::make_unique<Controller>(*this)) {
    context_.host = this;
    context_.slice = &clock_.slice();
    context_.services = services_;
    functions_.attach(context_);
    services_[kMachine] = this;
    mips::set32(context_.r[29], kFirstStack);
    controller_->add_to(devices_);
    devices_.unclaimed = [this](uint32_t address, uint64_t value, unsigned bytes, bool write) {
        if (!first_time(uint64_t(address) << 1 | (write ? 1 : 0))) return;
        if (write) nue_log_write(NUE_LOG_WARN, "ps1.bridge", nullptr, 0, "%u bytes, %llX, written to %08X, where no device is (from the function that returns to %08X)", bytes, static_cast<unsigned long long>(value), address, mips::lo32(context_.r[31]));
        else nue_log_write(NUE_LOG_WARN, "ps1.bridge", nullptr, 0, "%u bytes read from %08X, where no device is: 0 (from the function that returns to %08X)", bytes, address, mips::lo32(context_.r[31]));
    };
}
Machine::~Machine() = default;

std::unique_ptr<Machine> Machine::create(std::string* error) {
    ArenaConfig config;
    config.arena_size = kArenaBytes;
    config.reserve_alignment = 0x10000;                                      // the code adds a folded address to the base, and asks no more of it
    config.alloc_begin = kRamView;                                           // for a module that wants memory which the program can reach and the console does not have
    config.alloc_end = kPort1;
    nue_result result = NUE_OK;
    std::unique_ptr<Machine> machine(new Machine);
    machine->memory_ = ArenaMemory::create(config, &result);
    static constexpr struct { uint32_t address, bytes; } kParts[] = {{0, kRamView}, {kPort1, kPort1Bytes}, {kScratchpad, ArenaMemory::kGuestPage}, {kRom, kRomBytes}};
    for (const auto& part : kParts) if (machine->memory_ && NUE_SUCCEEDED(result)) result = machine->memory_->commit(part.address, part.bytes, kPageReadWrite);
    if (!machine->memory_ || NUE_FAILED(result)) {
        if (error) *error = std::string("the console's memory (512 MiB of addresses, 9 MiB in use) is not to be had: ") + nue_result_name(result);
        return nullptr;
    }
    std::memset(machine->base() + kPort1, 0xFF, kPort1Bytes);
    machine->set_region('A');
    return machine;
}

void Machine::set_region(char letter) { write_rom(base() + kRom, letter); }

uint8_t* Machine::memory(uint32_t physical, uint32_t bytes) { return memory_->host(physical, bytes); }

// ---------------------------------------------------------------------------------------------------- time and interrupts
void Machine::poll(Context& ctx, bool skip) {
    if (!skip) clock_.service();
    else if (!deliverable(ctx) && !clock_.skip())
        mips::fatal("ps1: the program waits at %08X (ra %08X) for something that never comes: no device has anything to do", ctx.pc, mips::lo32(ctx.r[31]));
    if (!deliverable(ctx)) return;
    if (!kernel_) mips::fatal("ps1: interrupt %03X at %08X, and the machine has no kernel to take it (Machine::set_kernel)", pending(), ctx.pc);
    in_exception_ = true;
    kernel_->interrupt(ctx, base());
    in_exception_ = false;
    let_through(ctx);                                                        // another one came meanwhile, or nobody acknowledged this one: the console would be in its handler again before the next instruction
}

void Machine::checkpoint(Context& ctx, uint8_t*) { poll(ctx); }

// ---------------------------------------------------------------------------------------------------- exceptions that the program asks for
void Machine::syscall(Context& ctx, uint8_t* base, uint32_t pc, uint32_t code) {
    if (!kernel_) mips::fatal("ps1: syscall %X at %08X, and the machine has no kernel to answer it (Machine::set_kernel)", mips::lo32(ctx.r[4]), pc);
    kernel_->syscall(ctx, base, pc, code);
    let_through(ctx);                                                        // the end of a critical section
}

void Machine::breakpoint(Context& ctx, uint8_t* base, uint32_t pc, uint32_t code) {
    if (!kernel_) mips::fatal("ps1: break %X at %08X, and the machine has no kernel to answer it (Machine::set_kernel)", code, pc);
    kernel_->breakpoint(ctx, base, pc, code);
    let_through(ctx);
}

// ---------------------------------------------------------------------------------------------------- devices
// The three views of a register are one register. What lies in the last quarter of the address space (the cache control register) has no other view.
static uint32_t register_at(uint32_t address) { return address >= 0xFFFE0000u ? address : Memory::fold(address); }

uint64_t Machine::device_read(Context&, uint32_t address, unsigned bytes) { return devices_.read(register_at(address), bytes); }
void Machine::device_write(Context&, uint32_t address, uint64_t value, unsigned bytes) { devices_.write(register_at(address), value, bytes); }

}  // namespace nue::legacy::ps1
