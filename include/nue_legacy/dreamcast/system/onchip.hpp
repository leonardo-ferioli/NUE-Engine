// The devices on the Dreamcast's processor (Hitachi called this one SH7091): timers, interrupt priorities, the DMA controller, the serial port, the watchdog, the control register of the caches, and the pins that tell
// which cable the picture goes out by. Registers from 0xFF000000 up, at the addresses that programs write.
//
//   OnChip chip(*machine);                                                machine: the console's machine::Bus
//   machine->onchip().add(0xFF000000, 0x01000000, chip, "SH7091");
//   chip.on_cache_control([&](uint32_t ccr) { machine->cache_control(ccr); });
//   chip.on_queue_target([&](unsigned queue, uint32_t qacr) { machine->set_queue_target(queue, qacr); });
//   Interrupts interrupts(holly, chip);  machine->set_interrupts(&interrupts);       system/interrupts.hpp
//   holly.set_channel2(&chip);
//   chip.serial().connect(&cable);  cable.connect(&chip.serial());                   or nothing: then what the program sends goes to the log
//
// Everything that counts is worked out from guest time when somebody looks. The clock gets an event only for what happens by itself: an interrupt that is open, the end of a transfer, a byte on the serial line. So it
// has to be gone before the machine is.
//
// It begins as the console's boot ROM leaves it for a program, since there is no boot ROM here (src/legacy/dreamcast/system/onchip/README.md has the values).
#pragma once

#include "nue_legacy/dreamcast/dreamcast.hpp"
#include "nue_legacy/dreamcast/system/parts.hpp"
#include "nue_legacy/machine/bus.hpp"
#include "nue_legacy/machine/device.hpp"
#include "nue_legacy/machine/serial.hpp"
#include "nue_legacy/sh/interrupts.hpp"

#include <cstdint>
#include <functional>
#include <memory>

namespace nue::legacy::dreamcast::system {

// What is plugged into the console's picture connector. The program reads it from two pins (PDTRA bits 8 and 9) and chooses its picture by it.
enum class VideoCable : uint8_t { vga = 0, none = 1, rgb = 2, composite = 3 };

struct OnChipSettings {
    VideoCable cable = VideoCable::composite;
    // How long the DMA controller takes, in processor cycles: each unit is read and written, and each of the two is an access of up to eight bytes, with a beat for every eight bytes more. Both 0: at once.
    uint32_t dma_access = 16, dma_beat = 2;
    uint32_t serial_line = 200;                                    // characters after which a line that the program sends to nobody goes to the log unfinished
    uint32_t report_limit = 64;                                    // how many different addresses without a register are written to the log, each once
};

class OnChip final : public machine::Device, public InterruptPart, public DmaChannel2 {
public:
    explicit OnChip(machine::Bus& bus, const OnChipSettings& settings = {});
    ~OnChip() override;
    OnChip(const OnChip&) = delete;
    OnChip& operator=(const OnChip&) = delete;

    // What other parts of the machine must know. Each is called in the middle of the program's write, after the register has its new value, and once more by reset().
    void on_cache_control(std::function<void(uint32_t ccr)> action);                                    // CCR, without the two bits that only empty a cache. An emptied instruction cache is Bus::wrote_code for all of main memory
    void on_queue_target(std::function<void(unsigned queue, uint32_t qacr)> action);                    // QACR0, QACR1
    // The watchdog ran out, and the program had asked for a reset then: a manual one, or one as after switching on. Without anyone here the log says it, and the program goes on.
    void on_watchdog_reset(std::function<void(bool manual)> action);

    void set_cable(VideoCable cable);                              // it can be changed while the program runs; programs look when they set their picture up
    machine::SerialPort& serial();                                 // SCIF
    void set_interrupt_event(uint32_t code);                       // INTEVT: the interrupt that the processor takes now (Interrupts::accepted)

    // As the boot ROM leaves it. Transfers and bytes that were on their way are gone; what is plugged in stays.
    void reset();

    // machine::Device. Also answers for 0x1F000000 to 0x1FFFFFFF, where the same registers are seen through the address translation.
    uint64_t read(uint32_t address, unsigned bytes) override;
    void write(uint32_t address, uint64_t value, unsigned bytes) override;

    // InterruptPart: the lines from 96 on, by the levels in IPRA to IPRC. `source` is the line. A line stays up until the program clears its flag.
    void raise(unsigned line) override;
    void lower(unsigned line) override;
    sh::Interrupt pending() override;

    // DmaChannel2: for Holly
    bool open() const override;
    uint32_t source() const override;
    void finished(uint32_t bytes) override;

private:
    struct Parts;
    std::unique_ptr<Parts> parts_;
};

}  // namespace nue::legacy::dreamcast::system
