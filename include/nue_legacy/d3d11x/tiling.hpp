// How the console lays a texture out in memory: sizes, offsets and the order of the texels. A game that places textures itself asks for these numbers, and the
// files on its disc hold texels in this order already. Plain computation: no GPU, no guest pointer.
//
// The GPU is of AMD's "Sea Islands" family; the names of the modes follow its public register reference. The equation of the 2D mode was measured on textures of a
// game, see docs/LEGACY_D3D11X.md.
#pragma once
#include "nue_legacy/d3d11x/types.hpp"

namespace nue::d3d11x::tiling {

// The numbers a game passes. A mode this layer does not know has valid() == false.
enum Mode : uint32_t {
    Depth2D0 = 0, Depth2D1 = 1, Depth2D2 = 2, Depth2D3 = 3, Depth2D4 = 4, Depth1D = 5, Depth2D6 = 6, Depth2D7 = 7, LinearAligned = 8, Display1D = 9, Display2D = 10,
    Thin1D = 13, Thin2D = 14, LinearGeneral = 31,
};
bool valid(uint32_t mode);

inline constexpr uint32_t kMaxLevels = 15;
struct Level {
    uint64_t offset = 0;                            // of the first slice, from the start of the plane
    uint64_t slice_bytes = 0;                       // of one slice
    uint32_t pitch = 0, rows = 0;                   // in elements (a pixel, or a block of a compressed format), with what the mode adds
    uint32_t width = 0, height = 0, slices = 0;     // in elements, without it
    uint32_t mode = LinearAligned;                  // small levels of a 2D texture fall back to 1D
};
enum class PlaneKind : uint32_t { Color = 1, HTile = 4, Depth = 7, Stencil = 8 };
struct Plane { PlaneKind kind = PlaneKind::Color; uint64_t offset = 0, size = 0; uint32_t element_bytes = 0; std::array<Level, kMaxLevels> levels{}; };
struct Layout {
    uint64_t size = 0;
    uint32_t alignment = 0, levels = 0, samples = 1, plane_count = 0;
    std::array<Plane, 3> planes{};                  // colour; or depth, stencil if the format has it, and HTILE
};

// The mode the console would choose for a texture; `bind` are BindFlags.
uint32_t best_mode(const ResourceDesc& d);
uint32_t best_depth_mode(const ResourceDesc& d);
// False: a mode or a format this layer does not know. `pitch` (elements): 0, or what the caller wants for the first level. `htile`: a depth texture has that plane.
bool compute(const ResourceDesc& d, uint32_t mode, Layout& out, uint32_t pitch = 0, bool htile = true);

// Where an element is, from the start of the texture.
uint64_t element_offset(const Layout& l, uint32_t plane, uint32_t level, uint32_t x, uint32_t y, uint32_t slice, uint32_t sample = 0);

// One slice of a level, between console memory (`memory`: the start of the texture) and rows of `row_pitch` bytes.
void read_slice(const Layout& l, uint32_t plane, uint32_t level, uint32_t slice, const std::byte* memory, std::byte* rows, uint32_t row_pitch);
void write_slice(const Layout& l, uint32_t plane, uint32_t level, uint32_t slice, std::byte* memory, const std::byte* rows, uint32_t row_pitch);

}  // namespace nue::d3d11x::tiling
