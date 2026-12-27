// The two places where the Color's picture is not the original's, so that one line renderer serves both (gb/gfx) and gbc/gfx only fills them in.
#pragma once

#include <cstdint>

namespace nue::legacy::gb::gfx {

// Attributes of a background tile (the Color's second bank at the address of the map); always 0 on the original.
enum Attribute : uint8_t { kPaletteMask = 0x07, kBank = 0x08, kFlipX = 0x20, kFlipY = 0x40, kInFront = 0x80 };

enum class Layer : uint8_t { background, object };                 // the window counts as background

struct Dot { uint16_t color = 0x7FFF; uint8_t shade = 0; };        // 15 bits, red low; shade 0 to 3 on the original

class Coloring {
public:
    virtual ~Coloring() = default;
    // `palette`: of the original 0 (BGP), or 0 and 1 for objects (OBP0, OBP1); of the Color 0 to 7. `index`: 1 to 3, or 0 for the background.
    virtual Dot color(Layer layer, unsigned palette, unsigned index) const = 0;
    // The attribute byte of a cell of the map: offset 1800 to 1FFF in video memory.
    virtual uint8_t attribute(uint16_t map_offset) const { (void)map_offset; return 0; }
    virtual bool by_position() const { return true; }              // objects: the one further left is in front; otherwise the first in object memory
    virtual bool background_can_be_switched_off() const { return true; }        // LCDC bit 0: on the Color it only says who wins
};

}  // namespace nue::legacy::gb::gfx
