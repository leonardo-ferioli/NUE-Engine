// The registers that are still those of a VGA card: bytes behind an index, in PRMVIO (sequencer, graphics controller), PRMCIO (CRT controller, attributes) and PRMDIO
// (palette). They are remembered; the display takes its mode from the kernel (Nv2a::set_display) and not from here.
#pragma once
#include <array>
#include <cstdint>

namespace nue::legacy::xbox::gfx {

class Vga {
public:
    Vga();
    void mode(uint32_t width, uint32_t height, uint32_t pitch, uint32_t bytes_per_pixel, uint32_t total_lines);      // the CRT controller as the kernel leaves it

    // `port`: of a VGA card, 0x3C0 to 0x3DF; which is what the low bits of the three blocks' addresses are. False: there is no such register.
    bool read(uint32_t port, bool in_blank, uint8_t& value);
    bool write(uint32_t port, uint8_t value);
    uint8_t crtc(uint8_t index) const { return crtc_[index]; }
    const std::array<uint8_t, 768>& palette() const { return palette_; }

private:
    std::array<uint8_t, 256> crtc_{};
    std::array<uint8_t, 32> attribute_{};
    std::array<uint8_t, 8> sequencer_{};
    std::array<uint8_t, 16> graphics_{};
    std::array<uint8_t, 768> palette_{};                            // red, green, blue of 256 entries: the ramp of the picture's three channels
    uint8_t crtc_index_ = 0, attribute_index_ = 0, sequencer_index_ = 0, graphics_index_ = 0, misc_ = 0xE3, mask_ = 0xFF;
    uint16_t palette_read_ = 0, palette_write_ = 0;                 // of bytes
    bool attribute_data_ = false;                                   // the attribute port takes index and data in turn
};

}  // namespace nue::legacy::xbox::gfx
