// Where a texture lies in memory, read from the words of its stage: the order of its texels, its levels and faces, and how many bytes it takes in all.
#pragma once
#include "fragment/texture_view.hpp"
#include "texture/format.hpp"

#include <array>

namespace nue::legacy::xbox::gfx::tex {

constexpr uint32_t kMostLevels = 16;
constexpr uint32_t kFaceStep = 128;                                 // each face of a cube begins at a multiple of so many bytes, counted from the first one
constexpr uint32_t kBorderTexels = 4;                               // on each side, when the border is part of the texture

struct Level {
    uint32_t at = 0;                                                // from where its face begins
    uint32_t bytes = 0;                                             // of one face
    uint32_t width = 1, height = 1, depth = 1;                      // in texels, as it lies in memory
};
struct TextureLayout {
    uint32_t number = 0;                                            // the colour format
    const ColorFormat* format = nullptr;
    frag::Shape shape = frag::Shape::Flat;
    uint32_t axes = 2;                                              // 1 to 3
    bool border = false;
    uint32_t pitch = 0;                                             // bytes from row to row; for Linear only
    uint32_t faces = 1, face_bytes = 0;                             // face_bytes: from face to face
    uint32_t levels = 1;
    std::array<Level, kMostLevels> level{};
    uint32_t bytes = 0;                                             // from the first byte that belongs to it to the last

    uint32_t at(uint32_t face, uint32_t n) const { return face * face_bytes + level[n].at; }
};

enum class Problem : uint8_t {
    None,
    UnknownFormat,
    RowsNotFlat,                                                    // a cube or a volume of a format in rows: the chip reads those in two dimensions only
    CubeNotSquare,                                                  // the chip refuses it too
    TooLarge,                                                       // for the renderer, or for any memory of the console
};
// `out` has its number, format and shape even when there is a problem: the shader reads something of that shape.
Problem texture_layout(const KelvinState& state, unsigned stage, TextureLayout& out);

// Physical address of its first byte.
uint32_t texture_address(const KelvinState& state, unsigned stage);

// Of kTexturePalette: where it lies, and how many colours it has.
struct Palette { uint32_t address = 0, colors = 256; };
Palette palette_of(const KelvinState& state, unsigned stage);

}  // namespace nue::legacy::xbox::gfx::tex
