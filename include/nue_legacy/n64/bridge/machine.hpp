// The machine that a recompiled Nintendo 64 program runs in: memory, the code that is in memory now, and the host functions that replace libultra's.
//
//   auto machine = Machine::create({}, &error);
//   machine->add_functions(os_functions());                         every module's table
//   machine->add_code(my_game_module);                              all of its sections; none is in memory yet
//   machine->loaded(rom_offset, physical, bytes);                    a part of the cartridge was copied to RDRAM: the sections in it can be called there
#pragma once

#include "nue_legacy/guest_memory.hpp"
#include "nue_legacy/mips/function_table.hpp"
#include "nue_legacy/mips/strand.hpp"
#include "nue_legacy/n64/n64.hpp"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace nue::legacy::n64 {

class Machine final : public mips::Host<Context>, public mips::Bus {
public:
    struct Options { uint32_t rdram_bytes = 8u << 20; };                                  // 4 MiB: a console without the Expansion Pak
    static std::unique_ptr<Machine> create(const Options& options, std::string* error);
    ~Machine() override;

    uint8_t* base() const { return memory_->base(); }
    ArenaMemory& arena() { return *memory_; }                                             // committed: RDRAM, DMEM and IMEM, SRAM, a page for the layer's own objects at kLayerMemory
    uint32_t rdram_bytes() const { return options_.rdram_bytes; }
    mips::FunctionTable<Context>& functions() { return functions_; }
    // For the programs that touch a register although their libultra is replaced (physical addresses 0x0404xxxx to 0x048xxxxx): audio, video and the signal processor add theirs. Reads that nobody claims give 0
    // and are logged once with their name.
    mips::DeviceMap& devices() { return devices_; }
    void set_service(unsigned number, void* object) { services_[number] = object; }
    void prepare(Context& ctx) const;                                                       // a context for a new guest thread
    // Memory for an object of the layer that programs get a pointer to (the cartridge's OSPiHandle, for one): zeroed, 16-byte aligned, in the page at kLayerMemory, as a cached address (0x8080xxxx). It is never
    // given back. 0: the page is full.
    uint32_t allocate(uint32_t bytes);

    void add_functions(std::span<const HostFunction> functions);
    mips::Function<Context>* find(std::string_view name) const;
    void add_code(const mips::CodeModule<Context>& module);                                // binds its imports. Not found: they stop with their name when they are called
    const std::vector<std::string>& missing_imports() const { return missing_; }
    // CodeSection::key is the ROM offset. Sections that lie whole inside [rom_offset, rom_offset + bytes) are now at physical + their offset in it; whatever was there is forgotten.
    void loaded(uint32_t rom_offset, uint32_t physical, uint32_t bytes);
    void unloaded(uint32_t physical, uint32_t bytes) { functions_.remove(physical, bytes); }

    // Called at checkpoints: in loops, when the code was made with them.
    void set_scheduler(std::function<void(Context& ctx)> scheduler) { scheduler_ = std::move(scheduler); }
    template <class R = void, class... A> R call(Context& ctx, uint32_t address, A... arguments) { return mips::call_guest<Env, R>(ctx, base(), address, arguments...); }

    // ---- mips::Bus. Lines: 0 SP, 1 SI, 2 AI, 3 VI, 4 PI, 5 DP, the bits of MI_INTERRUPT
    void raise(unsigned line) override { interrupts_ |= 1u << line; }
    void lower(unsigned line) override { interrupts_ &= ~(1u << line); }
    mips::Clock& clock() override { return clock_; }
    uint8_t* memory(uint32_t physical, uint32_t bytes) override;

    // ---- mips::Host
    void run(Context& ctx, uint8_t* base, uint32_t until) override { functions_.run(ctx, base, until); }
    void checkpoint(Context& ctx, uint8_t* base) override;
    void missing(Context& ctx, uint8_t* base) override;                                    // names the import, or the ROM sections that belong at the address; then it stops
    void breakpoint(Context& ctx, uint8_t* base, uint32_t pc, uint32_t code) override;
    uint64_t cop0_read(Context& ctx, unsigned reg) override;                                // 9 Count, 12 Status
    void cop0_write(Context& ctx, unsigned reg, uint64_t value) override;                   // Status: bit 26 changes how the floating point registers are numbered
    uint64_t device_read(Context& ctx, uint32_t address, unsigned bytes) override;
    void device_write(Context& ctx, uint32_t address, uint64_t value, unsigned bytes) override;

private:
    explicit Machine(const Options& options) : options_(options) {}
    Options options_;
    std::unique_ptr<ArenaMemory> memory_;
    mips::FunctionTable<Context> functions_{Memory::code_mask};
    mips::DeviceMap devices_;
    mips::Clock clock_;
    void* services_[kServiceCount] = {};
    std::vector<HostFunction> host_;
    std::vector<const mips::CodeModule<Context>*> modules_;
    std::vector<std::string> missing_;
    std::function<void(Context&)> scheduler_;
    uint32_t interrupts_ = 0;
    uint32_t layer_used_ = 0;                                                               // bytes given by allocate()
};

}  // namespace nue::legacy::n64
