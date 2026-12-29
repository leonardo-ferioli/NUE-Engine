// PRAMDAC: the clocks and the timings of the picture. The kernel's mode setting has written them before a game runs, and a game only reads them; what they hold here is what
// it would have left, and only the core clock acts: PTIMER counts with it.
#include "device/chip.hpp"

namespace nue::legacy::xbox::gfx {
namespace {

enum : uint32_t { kCorePll = 0x500, kMemoryPll = 0x504, kPixelPll = 0x508, kTestCounter = 0x514 };
constexpr uint32_t kCrystal = 16666666;                             // hertz
constexpr Known kKnown[] = {{0x100}, {0x140}, {0x300}, {kCorePll, 6}, {0x520, 2}, {0x600}, {0x630}, {0x800, 16}, {0x848}, {0x880, 14}};

}  // namespace

// A PLL word: divider in bits 0-7, multiplier in 8-15, a power of two to divide by in 16-18.
uint32_t core_clock(const Chip& chip) {
    const uint32_t word = chip.pramdac.get(kCorePll), m = word & 0xFF, n = word >> 8 & 0xFF, p = word >> 16 & 7;
    if (!m || !n) return kCrystal;                                  // a clock that stands still would hang whoever waits for time to pass
    return uint32_t(std::min<uint64_t>((uint64_t(kCrystal) * n >> p) / m, 0xFFFFFFFF));
}

void pramdac_reset(Chip& chip) {
    chip.pramdac.set(kCorePll, 0x00011C01);                         // 233 MHz
    chip.pramdac.set(kMemoryPll, 0x00011801);                       // 200 MHz
    chip.pramdac.set(kPixelPll, 0x0002A219);                        // 27 MHz
    chip.pramdac.set(0x600, 0x00000101);                            // general control: 8 bits per channel through the palette
    pramdac_mode(chip, 640, 480, 525);
}

void pramdac_mode(Chip& chip, uint32_t width, uint32_t height, uint32_t total_lines) {
    if (!width || !height) return;
    const uint32_t line = width > 720 ? width * 5 / 4 : 858;        // pixel times in a line
    const uint32_t vertical[] = {height - 1, total_lines - 1, height - 1, height + 9, height + 12, 0, height - 1};
    const uint32_t horizontal[] = {width - 1, line - 1, width - 1, width + 16, width + 80, 0, width - 1};
    for (uint32_t n = 0; n < 7; ++n) {
        chip.pramdac.set(0x800 + 4 * n, vertical[n]);               // display end, total, fetch end, sync start and end, valid start and end
        chip.pramdac.set(0x820 + 4 * n, horizontal[n]);
    }
}

uint32_t pramdac_read(Chip& chip, uint32_t offset) {
    if (offset == kTestCounter) return 0xE8000000;                  // all PLLs have locked
    if (!is_known(kKnown, offset)) chip.unknowns.access(0x680000 + offset, false, 0);
    return chip.pramdac.get(offset);
}

void pramdac_write(Chip& chip, uint32_t offset, uint32_t value) {
    if (!is_known(kKnown, offset)) chip.unknowns.access(0x680000 + offset, true, value);
    if (offset == kCorePll) {
        chip.timer.keep();
        chip.pramdac.set(offset, value);
        return chip.timer.schedule();
    }
    chip.pramdac.set(offset, value);
}

}  // namespace nue::legacy::xbox::gfx
