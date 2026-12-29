// PBUS: the chip's side of the bus, and at 0x1800 the PCI configuration that the kernel's PCI functions show as well.
#include "device/chip.hpp"

namespace nue::legacy::xbox::gfx {
namespace {

// 0x1218 and around: the ROM that the chip does not have on this console. 0x1200, 0x1214: strap and debug words.
constexpr Known kKnown[] = {{0x080, 4}, {0x100}, {0x140}, {0x200, 8}, {0x800, 64}};

}  // namespace

void pbus_reset(Chip& chip) {
    chip.pbus.set(0x1800, 0x02A010DE);                              // device and vendor
    chip.pbus.set(0x1804, 0x02B00007);                              // status; bus master, memory and ports on
    chip.pbus.set(0x1808, 0x030000A1);                              // a VGA controller, revision A1
    chip.pbus.set(0x180C, 0x0000F800);                              // latency timer
    chip.pbus.set(0x1810, 0xFD000000);                              // the registers
    chip.pbus.set(0x1814, 0xF0000008);                              // RAM through the chip
    chip.pbus.set(0x183C, 0x05010103);                              // interrupt line 3, pin A
    chip.pbus.set(0x1844, 0x00200002);                              // AGP capability, its status and command
    chip.pbus.set(0x1848, 0x1F000017);
    chip.pbus.set(0x184C, 0x1F000114);
}

uint32_t pbus_read(Chip& chip, uint32_t offset) {
    if (!is_known(kKnown, offset)) chip.unknowns.access(0x1000 + offset, false, 0);
    return chip.pbus.get(offset);
}

void pbus_write(Chip& chip, uint32_t offset, uint32_t value) {
    switch (offset) {
        case 0x100: chip.pbus.drop(0x100, value); return chip.update_line();
        case 0x140: chip.pbus.set(0x140, value); return chip.update_line();
        case 0x800: case 0x808: return;                             // who the device is does not change
        default: break;
    }
    if (!is_known(kKnown, offset)) chip.unknowns.access(0x1000 + offset, true, value);
    chip.pbus.set(offset, value);
}

}  // namespace nue::legacy::xbox::gfx
