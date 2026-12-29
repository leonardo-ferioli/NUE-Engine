// The 2D engine that the Game Boy Advance and the Nintendo DS have in common, one line at a time: tile layers, rotated layers, bitmaps, objects, windows, blending. It
// knows no registers and no addresses: whoever has them (gba/gfx, nds/gfx) says here what a layer is, line by line, and gets colours back.
//
// A colour is 15 bits, red in the lowest five. In the line of a layer bit 15 says that there is something: 0 is a hole.
#pragma once
#include <array>
#include <cstdint>
#include <span>

namespace nue::legacy::tile2d {

inline constexpr uint32_t kMaxWidth = 256, kPageShift = 14;
inline constexpr uint16_t kOpaque = 0x8000;
using Line = std::array<uint16_t, kMaxWidth>;

// Memory in pages of 16 KiB: the Nintendo DS puts it together from banks. A page that is null reads as 0; addresses wrap at pages.size() (a power of two).
struct View {
    std::span<const uint8_t* const> pages;
    uint8_t byte(uint32_t a) const { const uint8_t* p = page(a); return p ? p[a & 0x3FFF] : uint8_t(0); }
    uint16_t half(uint32_t a) const { const uint8_t* p = page(a); a &= 0x3FFE; return p ? uint16_t(p[a] | p[a + 1] << 8) : uint16_t(0); }
    const uint8_t* page(uint32_t a) const { return pages.empty() ? nullptr : pages[(a >> kPageShift) & (pages.size() - 1)]; }
};
// 256 colours as they are in palette memory; for the extended palettes of the Nintendo DS, 16 of these one after the other, or null.
struct Palette { const uint16_t* standard = nullptr; const uint16_t* extended = nullptr; };

// Blocks whose first pixel stands for all. `row`: how many lines of its block are above this one. The consoles count that themselves and compare with the height, which
// matters when a game changes the height in the middle of a picture; -1: y % height.
struct Mosaic { uint32_t width = 1, height = 1; int32_t row = -1; };

// A layer of tiles that scrolls.
struct TextLayer {
    uint32_t tiles = 0, map = 0;                // byte offsets in the view; tiles begin at multiples of 8, maps at multiples of 2
    uint32_t width = 256, height = 256;         // 256 or 512
    uint32_t x = 0, y = 0;                      // scroll
    bool colors256 = false;
    bool mosaic = false;
};
// Like every function here that fills a Line: the pixels from `width` on are holes.
void draw_text(const TextLayer& layer, const View& memory, const Palette& palette, Mosaic mosaic, uint32_t y, uint32_t width, Line& out);

// A layer that is turned and scaled. x and y are the place in the layer of the line's first pixel, 8 bits of fraction: the caller steps them from line to line, and with
// `mosaic` only from block to block of mosaic.height lines, as the consoles do (only mosaic.width is read here).
enum class Surface : uint8_t {
    Tiles8,                                     // a map of bytes, tiles of 256 colours
    Tiles16,                                    // a map of 16-bit entries with flips and palette (Nintendo DS)
    Bitmap8,                                    // one byte a pixel
    Bitmap15,                                   // colours
};
struct AffineLayer {
    Surface surface = Surface::Tiles8;
    uint32_t tiles = 0, map = 0;                // byte offsets in the view. A bitmap begins at `tiles`
    uint32_t width = 128, height = 128;
    int32_t x = 0, y = 0, dx = 256, dy = 0;
    bool wrap = false, mosaic = false;
    bool alpha_bit = false;                     // Bitmap15: bit 15 of the pixel says that it is there (Nintendo DS); otherwise all are
};
void draw_affine(const AffineLayer& layer, const View& memory, const Palette& palette, Mosaic mosaic, uint32_t width, Line& out);

// ---- objects
struct ObjectRules {                            // where the two consoles differ; as it stands here, the Game Boy Advance
    uint32_t screen_width = 240;
    bool two_dimensional = true;                // tiles of an object in a sheet of 32 tiles
    uint32_t tile_unit = 32;                    // bytes per tile number in the other arrangement
    uint32_t bitmap_unit = 128;                 // the same for bitmap objects; 0: sheet of `bitmap_sheet` pixels
    uint32_t bitmap_sheet = 128;
    uint32_t cycles = 1210;                     // Game Boy Advance: objects past them are not drawn. 0: no limit
    uint32_t first_tile = 0;                    // tile numbers below it are not shown (bitmap modes of the Game Boy Advance: 512)
    // Both consoles show the object of the lowest priority number, and of two with the same the one that comes first. true, Nintendo DS: that is all. false, Game Boy
    // Advance: a hole of an object also gives its priority to what an earlier object of a higher number has already drawn there (README.md, "Who is in front").
    bool order_by_priority = false;
    bool bitmaps = false;                       // mode 3 is a bitmap object (Nintendo DS)
    bool strict_sheet = true;                   // two_dimensional: an object that leaves the sheet at the right goes on at the left of the same row, and of a tile number of
                                                // 256 colours bit 0 counts for nothing (Game Boy Advance). false: numbers simply add up
    bool top_only = true;                       // an object that reaches past line 255 is seen at the top alone (Game Boy Advance). false: at both ends
};
// The Nintendo DS. What DISPCNT says goes in afterwards: two_dimensional, tile_unit, bitmap_unit, bitmap_sheet.
constexpr ObjectRules nintendo_ds_objects() {
    ObjectRules r;
    r.screen_width = 256;
    r.cycles = 0;
    r.order_by_priority = r.bitmaps = true;
    r.strict_sheet = r.top_only = false;
    return r;
}
struct ObjectPixel {
    uint16_t color = 0;                         // with kOpaque
    uint8_t priority = 4;
    uint8_t alpha = 0;                          // bitmap objects: 1 to 16. Others: 0
    bool blended = false, window = false;       // `window`: a pixel of the object window; it may stand beside a color of another object
};
using ObjectLine = std::array<ObjectPixel, kMaxWidth>;
// `attributes`: the 1 KiB of object memory.
void draw_objects(const uint8_t* attributes, const View& memory, const Palette& palette, const ObjectRules& rules, Mosaic mosaic, uint32_t y, ObjectLine& out);

// ---- composition
// `right` and `bottom` are the first pixel and line outside. When they are lower than `left` and `top` the window goes round the edge of the screen; when they are the same
// there is none.
struct Window { bool on = false; uint32_t left = 0, right = 0, top = 0, bottom = 0; uint8_t layers = 0x3F; };       // `layers`: bits 0 to 3 backgrounds, 4 objects, 5 effects
struct Composition {
    std::array<const Line*, 4> backgrounds{};                                               // null: off
    std::array<uint8_t, 4> priority{};
    const ObjectLine* objects = nullptr;
    uint16_t backdrop = 0;
    Window windows[2];
    bool object_window = false;
    uint8_t object_window_layers = 0x3F, outside_layers = 0x3F;                             // `outside`: where no window is, when one is on
    uint8_t effect = 0;                                                                     // 0 none, 1 blend, 2 brighter, 3 darker
    uint8_t first = 0, second = 0;                                                          // targets: bits 0 to 3 backgrounds, 4 objects, 5 backdrop
    uint32_t eva = 0, evb = 0, evy = 0;                                                     // sixteenths, at most 16
    const std::array<uint8_t, kMaxWidth>* alpha0 = nullptr;                                 // Nintendo DS: the 3D picture is background 0, with its own alpha, 0 to 31
};
void compose(const Composition& c, uint32_t y, uint32_t width, uint16_t* out);              // colours of 15 bits, with the arithmetic of the Game Boy Advance

// The same as the Nintendo DS does it, whose engines have six bits a channel (a palette's five are the upper ones): effects come out finer, and the 3D picture keeps what it
// has. A pixel of `out`: bits 0 to 5 red, 8 to 13 green, 16 to 21 blue. `picture` is the 3D picture's line in the same form with alpha in bits 24 to 28, and takes the place
// of backgrounds[0] and alpha0; null: background 0 is what the composition says.
void compose_wide(const Composition& c, const uint32_t* picture, uint32_t y, uint32_t width, uint32_t* out);

}  // namespace nue::legacy::tile2d
