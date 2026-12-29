#include "device/vga.hpp"

namespace nue::legacy::xbox::gfx {

Vga::Vga() {
    for (unsigned n = 0; n < 256; ++n) palette_[3 * n] = palette_[3 * n + 1] = palette_[3 * n + 2] = uint8_t(n);
    mode(640, 480, 640 * 4, 4, 525);
}

void Vga::mode(uint32_t width, uint32_t height, uint32_t pitch, uint32_t bytes_per_pixel, uint32_t total_lines) {
    if (!width || !height) return;
    const uint32_t across = width / 8, total_across = (width > 720 ? width * 5 / 4 : 858) / 8, end = height - 1, total = total_lines - 2, row = pitch / 8;
    crtc_[0x00] = uint8_t(total_across - 5);
    crtc_[0x01] = crtc_[0x02] = uint8_t(across - 1);
    crtc_[0x03] = uint8_t(0x80 | ((total_across - 1) & 0x1F));
    crtc_[0x04] = uint8_t(across + 2);
    crtc_[0x05] = uint8_t(((total_across - 1) & 0x20) << 2 | ((across + 10) & 0x1F));
    crtc_[0x06] = uint8_t(total);
    crtc_[0x07] = uint8_t((total >> 8 & 1) | (end >> 8 & 1) << 1 | (end >> 8 & 1) << 2 | (end >> 8 & 1) << 3 | 0x10 | (total >> 9 & 1) << 5 | (end >> 9 & 1) << 6 | (end >> 9 & 1) << 7);
    crtc_[0x09] = 0x40;
    crtc_[0x10] = uint8_t(end + 10);
    crtc_[0x11] = uint8_t((end + 13) & 0x0F);
    crtc_[0x12] = crtc_[0x15] = uint8_t(end);
    crtc_[0x13] = uint8_t(row);                                     // the pitch in units of 8 bytes; its high bits are in 0x19
    crtc_[0x16] = uint8_t(total);
    crtc_[0x17] = 0xE3;
    crtc_[0x18] = 0xFF;
    crtc_[0x19] = uint8_t(row >> 8 << 5);
    crtc_[0x25] = uint8_t((total >> 10 & 1) | (end >> 10 & 1) << 1 | (end >> 10 & 1) << 2 | (end >> 10 & 1) << 3);
    crtc_[0x28] = uint8_t(0x80 | (bytes_per_pixel == 4 ? 3 : bytes_per_pixel == 2 ? 2 : 1));     // pixel size, and the display on
}

bool Vga::read(uint32_t port, bool in_blank, uint8_t& value) {
    switch (port) {
        case 0x3C0: value = attribute_index_; return true;
        case 0x3C1: value = attribute_[attribute_index_ & 31]; return true;
        case 0x3C2: value = in_blank ? 0x80 : 0; return true;
        case 0x3C4: value = sequencer_index_; return true;
        case 0x3C5: value = sequencer_[sequencer_index_ & 7]; return true;
        case 0x3C6: value = mask_; return true;
        case 0x3C7: value = 0; return true;
        case 0x3C8: value = uint8_t(palette_write_ / 3); return true;
        case 0x3C9: value = palette_[palette_read_]; palette_read_ = uint16_t((palette_read_ + 1) % 768); return true;
        case 0x3CC: value = misc_; return true;
        case 0x3CE: value = graphics_index_; return true;
        case 0x3CF: value = graphics_[graphics_index_ & 15]; return true;
        case 0x3D4: value = crtc_index_; return true;
        case 0x3D5: value = crtc_[crtc_index_]; return true;
        case 0x3DA: value = in_blank ? 0x09 : 0; attribute_data_ = false; return true;      // bit 3 vertical retrace, bit 0 no picture; the attribute port waits for an index
        default: value = 0; return false;
    }
}

bool Vga::write(uint32_t port, uint8_t value) {
    switch (port) {
        case 0x3C0:
            if (attribute_data_) attribute_[attribute_index_ & 31] = value; else attribute_index_ = value;
            attribute_data_ = !attribute_data_;
            return true;
        case 0x3C2: misc_ = value; return true;
        case 0x3C4: sequencer_index_ = value; return true;
        case 0x3C5: sequencer_[sequencer_index_ & 7] = value; return true;
        case 0x3C6: mask_ = value; return true;
        case 0x3C7: palette_read_ = uint16_t(value * 3); return true;
        case 0x3C8: palette_write_ = uint16_t(value * 3); return true;
        case 0x3C9: palette_[palette_write_] = value; palette_write_ = uint16_t((palette_write_ + 1) % 768); return true;
        case 0x3CE: graphics_index_ = value; return true;
        case 0x3CF: graphics_[graphics_index_ & 15] = value; return true;
        case 0x3D4: crtc_index_ = value; return true;
        case 0x3D5: crtc_[crtc_index_] = value; return true;
        case 0x3DA: return true;
        default: return false;
    }
}

}  // namespace nue::legacy::xbox::gfx
