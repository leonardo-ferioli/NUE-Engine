#include "rom_words.hpp"

#include "nue/core.h"

#include <algorithm>

namespace nue::legacy::dreamcast::system::bootrom {

static_assert(BootRom::kFontBytes == 536496);

namespace {
struct Word { uint32_t at, value; };
constexpr Word kWords[] = {{0x08, 0x44094409}, {0x1C, 0x71294118}, {0x44C, 0xE303D463}};
constexpr uint32_t kFontAt = physical(BootRom::kFont);
}  // namespace

void RomWords::set_font(std::span<const uint8_t> font) { font_.assign(font.begin(), font.begin() + std::ptrdiff_t(std::min<size_t>(font.size(), BootRom::kFontBytes))); }

uint8_t RomWords::byte(uint32_t offset) const {
    if (offset - kFontAt < font_.size()) return font_[offset - kFontAt];
    for (const Word& w : kWords) if (offset - w.at < 4) return uint8_t(w.value >> 8 * (offset - w.at));
    return 0;
}

uint64_t RomWords::read(uint32_t address, unsigned bytes) {
    uint64_t value = 0;
    for (unsigned i = 0; i < bytes; ++i) value |= uint64_t(byte((address + i) & (kBytes - 1))) << 8 * i;
    return value;
}

void RomWords::write(uint32_t address, uint64_t value, unsigned) {
    if (complained_) return;
    complained_ = true;
    nue_log_write(NUE_LOG_WARN, "dreamcast.system", nullptr, 0, "boot ROM: %X written to %08X, which cannot be written", unsigned(value), unsigned(address));
}

}  // namespace nue::legacy::dreamcast::system::bootrom
