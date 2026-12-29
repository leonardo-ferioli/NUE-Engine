// The state that changes the code of a fragment shader, as fields and as the first words of its key; the combiners' words follow. What only changes a number is a
// constant (layout.hpp), and what a setting makes meaningless is 0, so that it does not make a second copy of a shader.
#pragma once
#include "fragment/combiner_state.hpp"
#include "fragment/texture_view.hpp"

namespace nue::legacy::xbox::gfx::frag {

// What a texture stage does with its coordinates, by the chip's numbers. 13 to 1F are not used. The comments say in which stages a program can stand.
enum class Program : uint8_t {
    None = 0,
    Flat = 1, Volume = 2, Cube = 3, PassThrough = 4, ClipPlane = 5,                             // all
    Bump = 6, BumpLuminance = 7,                                                                // 1 to 3
    Brdf = 8, DotFlat = 9, DotDepth = 0xA,                                                      // 2 and 3
    DotReflectDiffuse = 0xB,                                                                    // 2
    DotReflectSpecular = 0xC, DotVolume = 0xD, DotCube = 0xE,                                   // 3
    DependentAlphaRed = 0xF, DependentGreenBlue = 0x10,                                         // 1 to 3
    DotProduct = 0x11,                                                                          // 1 and 2
    DotReflectConstant = 0x12,                                                                  // 3
};
bool can_stand(Program program, uint32_t stage);
bool samples(Program program);                                      // reads its texture
bool makes_dot(Program program);                                    // of its coordinates and an earlier stage
bool reads_source(Program program);                                 // an earlier stage that the state names

enum class ColorKey : uint8_t { Off, Alpha, All, Kill };            // what becomes 0 where a texel has the key's colour
enum class Kernel : uint8_t { None, Quincunx, Gaussian };           // filters that the chip has and a modern renderer does not
enum class FogCurve : uint8_t { Vertex, Exp, ExpAbsolute, Exp2 };   // of the factor: as it comes from the vertices, or computed from the distance

struct Stage {
    Program program = Program::None;
    Shape shape = Shape::Flat;
    Texels texels = Texels::Color;
    uint8_t dot_mapping = 0;                                        // 0 to 7: how the source's channels become a vector
    uint8_t source = 0;                                             // the earlier stage that it reads
    uint8_t signs = 0, inverted = 0;                                // channels, bit 0 red to bit 3 alpha
    ColorKey color_key = ColorKey::Off;
    bool alpha_kill = false;
    bool four_texels = false;                                       // the linear filter in the shader: colour key and depth comparison come before it
    Kernel kernel = Kernel::None;
    uint8_t compare = 0;                                            // 0 to 7, of a depth texture
    bool cube_border = false;                                       // a cube map with border texels. For other shapes the border is only a scale and an offset
};

struct Flags {
    std::array<Stage, 4> stage{};
    CombinerWords combiners;
    bool two_sided = false, flat = false;                           // of the vertex colours, when something reads them
    FogCurve fog = FogCurve::Vertex;
    uint8_t alpha_test = 7;                                         // 0 never to 7 always
    bool depth_is_w = false;                                        // the w-buffer
    bool depth_float = false;                                       // of a depth that the shader writes: not cut to whole numbers

    bool dot_depth() const { return stage[2].program == Program::DotDepth || stage[3].program == Program::DotDepth; }
    bool writes_depth() const { return depth_is_w || dot_depth(); }
};

Flags flags_of(const KelvinState& state);
void append(const Flags& flags, Key& key);
Flags read_flags(const Key& key);

}  // namespace nue::legacy::xbox::gfx::frag
