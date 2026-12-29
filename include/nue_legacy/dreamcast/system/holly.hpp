// The system bus of the Dreamcast, inside of the chip that Sega called Holly: which events reach the processor and how urgently, and every transfer that goes on by itself (channel 2 to the tile accelerator,
// sorted lists of polygons, controllers, the disc, sound memory and the expansion port, the PowerVR2).
//
//   Holly holly(machine);                                                 machine: the console's machine::Bus
//   machine.devices().add(0x005F6800, 0x1500, holly, "Holly");            the disc drive has 0x005F7000 to 0x005F70FF of it: add it afterwards
//   holly.set_channel2(&chip);  holly.set_maple(&controllers);  holly.set_gd(&drive);
//
// As an InterruptPart it has the lines 0 to 95 of dreamcast::Line. The console's interrupt controller (onchip/interrupts.hpp) hands them on, and with them the ends of Holly's own transfers, which go out
// through Bus::raise like everything else that happens.
//
// Data go where the registers say through Bus::read_block and write_block: Holly knows addresses and no device. A transfer takes guest time. It moves a piece at a time, and a register that counts always agrees
// with the bytes that have moved. Its events are on the machine's clock: it has to be gone before the machine is.
#pragma once

#include "nue_legacy/dreamcast/dreamcast.hpp"
#include "nue_legacy/dreamcast/system/parts.hpp"
#include "nue_legacy/machine/bus.hpp"
#include "nue_legacy/machine/device.hpp"
#include "nue_legacy/sh/interrupts.hpp"

#include <cstdint>
#include <functional>
#include <memory>

namespace nue::legacy::dreamcast::system {

// How fast each transfer goes, in bytes a second. 0: at once. src/legacy/dreamcast/system/holly/README.md says where the values come from.
struct HollyRates {
    uint32_t channel2 = 800000000;                                 // 64 bits at 100 MHz
    uint32_t sort = 800000000;
    uint32_t power_vr = 800000000;
    uint32_t disc = 25000000;                                      // the bus. How fast the disc itself is, the drive says: it gives only what it has read
    uint32_t sound = 11300000;
    uint32_t expansion = 25000000;                                 // the other three channels of the G2 bus
    uint32_t maple_out = 2000000 / 8;                              // to a controller, when SB_MSYS asks for 2 Mbit/s
    uint32_t maple_in = 740000 / 8;                                // what controllers answer with
};

struct HollySettings {
    HollyRates rates;
    uint32_t piece = 0x4000;                                       // bytes that move at a time, at most: a transfer is one event of the clock for each
    uint8_t system_mode = 0x04;                                    // SB_G1SYSM. Low half, where the console was sold: 1 Japan and Asia, 4 America, 0xC Europe. High half: 0, one that was sold
    uint8_t revision = 0x0B;                                       // SB_SBREV
    // The part of main memory that transfers may touch before the program says so itself (SB_MDAPRO, SB_GDAPRO, SB_G2APRO, SB_PDAPRO): first and last MiB, seven bits each, from 0x08000000 on. A console that is
    // switched on allows nothing, 0x7F00, and its boot ROM opens all of it.
    uint16_t open_memory = 0x007F;
};

class Holly final : public machine::Device, public InterruptPart {
public:
    explicit Holly(machine::Bus& bus, const HollySettings& settings = {});
    ~Holly() override;
    Holly(const Holly&) = delete;
    Holly& operator=(const Holly&) = delete;

    // Who is at the other end. Without one, a transfer that needs it does not start, and the log says so; controllers are then not plugged in.
    void set_channel2(DmaChannel2* channel);
    void set_maple(MapleBus* controllers);
    void set_gd(GdData* drive);
    // The program asked for a reset of the console (SB_SFRES). Called in the middle of its write.
    void on_reset(std::function<void()> action);
    // As it is when the console is switched on. Transfers that were on their way are gone, and end with nothing.
    void reset();

    // Which way textures take that are written to 0x11000000 (`which` 0) and 0x13000000 (1): SB_LMMODE0 and 1. False: in the order of textures (the memory at 0x04000000), true: in that of the frame buffer
    // (0x05000000). Channel 2 does it by itself; whoever takes writes to these addresses asks here.
    bool texture_in_frame_order(unsigned which) const;

    // machine::Device
    uint64_t read(uint32_t address, unsigned bytes) override;
    void write(uint32_t address, uint64_t value, unsigned bytes) override;

    // InterruptPart. `source` of what waits is its line, the lowest one of its level.
    void raise(unsigned line) override;
    void lower(unsigned line) override;
    sh::Interrupt pending() override;

private:
    struct Parts;
    std::unique_ptr<Parts> parts_;
};

}  // namespace nue::legacy::dreamcast::system
