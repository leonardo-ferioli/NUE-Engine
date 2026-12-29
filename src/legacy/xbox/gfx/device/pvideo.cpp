// PVIDEO: the overlay, a second picture (YUV 4:2:2) that the display lays over the frame. The game fills one of two buffers' registers and then sets its bit in 0x8700.
#include "device/chip.hpp"

namespace nue::legacy::xbox::gfx {
namespace {

enum : uint32_t { kBuffer = 0x700, kStop = 0x704, kBase = 0x900, kLimit = 0x908, kLuminance = 0x910, kChrominance = 0x918, kOffset = 0x920, kSizeIn = 0x928, kPointIn = 0x930, kDsDx = 0x938,
                  kDtDy = 0x940, kPointOut = 0x948, kSizeOut = 0x950, kFormat = 0x958, kColorKey = 0xB00, kShown = 0xFFC /* not of the chip: the buffer on the display, plus 1 */ };

// Remembered only: debug words, luminance and chrominance (contrast, brightness, saturation, hue), limit.
constexpr Known kKnown[] = {{0x080, 8}, {0x100}, {0x140}, {kBuffer, 2}, {kBase, 24}, {kColorKey}};

uint32_t bit_of(uint32_t shown) { return shown == 1 ? 0x01 : shown == 2 ? 0x10 : 0; }

}  // namespace

uint32_t pvideo_read(Chip& chip, uint32_t offset) {
    if (offset == kStop) return 0;
    if (!is_known(kKnown, offset)) chip.unknowns.access(0x8000 + offset, false, 0);
    return offset == kShown ? 0 : chip.pvideo.get(offset);
}

void pvideo_write(Chip& chip, uint32_t offset, uint32_t value) {
    switch (offset) {
        case 0x100: chip.pvideo.drop(0x100, value); return chip.update_line();
        case 0x140: chip.pvideo.set(0x140, value); return chip.update_line();
        case kBuffer: {
            // The buffer whose bit is new takes the display over; the old one stays "in use" until the next blank, when the chip lets it go.
            const uint32_t before = bit_of(chip.pvideo.get(kShown));
            value &= 0x11;
            const uint32_t started = value & ~before ? value & ~before : value;
            if (!value) chip.pvideo.set(kShown, 0);
            else if (started & 0x01) chip.pvideo.set(kShown, 1);
            else chip.pvideo.set(kShown, 2);
            chip.pvideo.set(kBuffer, value);
            return chip.display.overlay_changed();
        }
        case kStop:
            // Bit 0 stops the overlay and frees both buffers; bit 4, only behind the present frame, makes no difference to a picture that is shown whole. A 0 stops nothing:
            // drivers write it before they start a buffer.
            if (!(value & 1) || chip.pvideo.get(kBuffer) == 0) return;
            chip.pvideo.set(kBuffer, 0);
            chip.pvideo.set(kShown, 0);
            return chip.display.overlay_changed();
        default: break;
    }
    if (offset == kShown || !is_known(kKnown, offset)) {
        chip.unknowns.access(0x8000 + offset, true, value);
        if (offset == kShown) return;
    }
    const bool changed = chip.pvideo.get(offset) != value;
    chip.pvideo.set(offset, value);
    // The registers of the buffer that is on the display, or the key, moved under it: the picture is another one.
    const uint32_t shown = chip.pvideo.get(kShown);
    if (changed && shown && (offset == kColorKey || (offset >= kBase && offset < kBase + 96 && (offset >> 2 & 1) + 1 == shown))) chip.display.flipped();
}

void pvideo_blank(Chip& chip) {
    const uint32_t used = chip.pvideo.get(kBuffer), shown = bit_of(chip.pvideo.get(kShown)), done = used & ~shown;
    if (!done) return;
    chip.pvideo.set(kBuffer, used & shown);
    chip.raise(chip.pvideo, done);                                  // the bits of the interrupt lie as those of the buffers
}

Picture::Overlay pvideo_overlay(const Chip& chip) {
    Picture::Overlay o;
    const uint32_t shown = chip.pvideo.get(kShown);
    if (!shown) return o;
    const auto reg = [&](uint32_t offset) { return chip.pvideo.get(offset + 4 * (shown - 1)); };
    const uint32_t format = reg(kFormat), in = reg(kPointIn), out = reg(kPointOut), size = reg(kSizeOut);
    o.width = int32_t(size & 0xFFF);
    o.height = int32_t(size >> 16 & 0xFFF);
    o.pitch = format & 0x1FFF;
    o.on = o.width && o.height && o.pitch && reg(kSizeIn);
    o.color_key = format >> 20 & 1;
    o.uyvy = !(format >> 16 & 3);
    o.address = (reg(kBase) + reg(kOffset)) & 0x07FFFFFF;
    o.key = chip.pvideo.get(kColorKey);
    o.from_x = float(in & 0x7FFF) / 16.0f;                          // 4 bits of fraction both ways; the lowest one down is not there
    o.from_y = float(in >> 17) / 8.0f;
    o.step_x = float(reg(kDsDx)) / 1048576.0f;
    o.step_y = float(reg(kDtDy)) / 1048576.0f;
    o.x = int32_t(out & 0xFFF);
    o.y = int32_t(out >> 16 & 0xFFF);
    return o;
}

}  // namespace nue::legacy::xbox::gfx
