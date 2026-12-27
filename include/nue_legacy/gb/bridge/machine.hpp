// The machine that a recompiled Game Boy program runs in: the processor's context with its bus, the 64 KiB as the program sees them, memory, the device map, the clock, the delivery of time. It knows no mapper, no
// picture and no sound: those are given to it. The Color uses the same machine with more memory (gbc/bridge).
//
//   Machine machine(rom, options);
//   machine.set_mapper(mapper);                                   gb/system
//   machine.devices().add(LCDC, 12, ppu, "picture");              each hardware module: registers at FF00-FF7F, 8000-9FFF, FE00-FEFF
//   machine.context().program = &game_program;                    what nue_sm83_recomp wrote; without it everything is interpreted
//   machine.start(Model::original);
//   machine.run_until(machine.now() + kTicksPerFrame);
#pragma once

#include "nue_legacy/gb/gb.hpp"
#include "nue_legacy/sm83/run.hpp"

#include <memory>
#include <span>
#include <vector>

namespace nue::legacy::gb {

struct MachineOptions {
    unsigned wram_banks = 2;                                       // of 4 KiB: 2, or 8 on the Color
    uint8_t memory_fill = 0;                                       // what work memory and high memory hold at the start; consoles have noise there
};

class Machine final : public Bus {
public:
    // `rom`: a whole number of banks of 16 KiB, at least two (gb/loader), and it must outlive the machine.
    Machine(std::span<const uint8_t> rom, const MachineOptions& options = {});
    ~Machine() override;
    Machine(const Machine&) = delete;
    Machine& operator=(const Machine&) = delete;

    sm83::Context& context() { return c_; }
    // A device answers every address that no page of memory covers. IF and IE are the machine's own; unclaimed registers read FF.
    machine::DeviceMap& devices() { return devices_; }
    void set_mapper(Mapper* mapper);
    void set_stop(StopUnit* stop) { stop_ = stop; }

    // Registers of the processor as the boot ROM of this model leaves them (sm83 at 0100). The devices have their own state at that moment.
    void start(Model model, bool color_game = false, bool header_checksum_is_zero = false);
    void run_until(uint64_t ticks) { sm83::run(c_, ticks); }

    // The mapper's banks or its memory changed: the pages are pointed at them again, and the processor looks before its next instruction. A write below 8000 does it by itself.
    void banks_changed();
    void select_wram(unsigned bank);                               // at D000: 1 to 7
    void set_double_speed(bool on);
    void wake() { c_.stopped = 0; sm83::attention(c_); }           // the end of STOP
    // While a transfer to object memory runs the processor reaches only high memory: `value` is what it reads everywhere else (-1: over)
    void set_bus_conflict(int value);

    std::span<uint8_t> wram() { return wram_; }
    std::span<uint8_t> hram() { return hram_; }                    // FF80 to FFFE

    // ---- Bus. The same address space as the processor's, 16 bits, bytes. No time passes
    void raise(unsigned line) override { c_.iflag |= uint8_t(1u << line); sm83::attention(c_); }
    machine::Clock& clock() override { return clock_; }
    uint32_t machine_cycle() const override { return c_.mcycle; }
    uint64_t read(uint32_t address, unsigned bytes) override;
    void write(uint32_t address, uint64_t value, unsigned bytes) override;

private:
    static uint8_t read_slow(sm83::Context& c, uint16_t address);
    static void write_slow(sm83::Context& c, uint16_t address, uint8_t value);
    static uint8_t peek_slow(const sm83::Context& c, uint16_t address);
    static uint64_t sync(sm83::Context& c);
    static void stop(sm83::Context& c);

    sm83::Context c_;
    std::span<const uint8_t> rom_;
    std::vector<uint8_t> wram_;
    uint8_t hram_[127] = {};
    machine::DeviceMap devices_;
    machine::Device* registers_[128] = {};                         // of devices_, looked up once
    machine::Clock clock_;
    Mapper* mapper_ = nullptr;
    StopUnit* stop_ = nullptr;
    int conflict_ = -1;
};

}  // namespace nue::legacy::gb
