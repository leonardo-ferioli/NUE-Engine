// The state that changes the code of a vertex shader, as fields and as the first words of its key. What only changes a number is a constant (layout.hpp), and what a setting
// makes meaningless is 0, so that it does not make a second copy of a shader.
#pragma once
#include "interface.hpp"

namespace nue::legacy::xbox::gfx::vtx {

enum class Fog : uint8_t { Off, Linear, Exp, Exp2, LinearAbsolute, ExpAbsolute, Exp2Absolute };
enum class FogFrom : uint8_t { SpecularAlpha, Radial, Planar, PlanarAbsolute, Coordinate };
enum class Light : uint8_t { Off, Infinite, Local, Spot };
enum class Source : uint8_t { Material, Diffuse, Specular };        // of a colour of the material: a register, or a colour of the vertex
enum class TexGen : uint8_t { Off, EyeLinear, ObjectLinear, Sphere, Reflection, Normal };

struct Materials { Source emission = Source::Material, ambient = Source::Material, diffuse = Source::Material, specular = Source::Material; };

struct Flags {
    bool program = false;
    uint32_t attributes = 0;                                        // that come with each vertex and that the shader reads; the others are constants

    // both kinds
    bool specular = false;                                          // the second colour reaches the picture
    bool specular_alpha = false;                                    // and keeps its alpha; otherwise 1
    bool point_parameters = false;
    Fog fog = Fog::Off;

    // the fixed function
    FogFrom fog_from = FogFrom::Coordinate;
    uint8_t skin = 0;                                               // 1 to 6: how many matrices, and whether the last weight is what the others leave
    bool normalize = false, infinite_viewer = false;
    bool lighting = false, two_sided = false, separate_specular = false, local_eye = false;
    std::array<Light, 8> lights{};
    Materials front, back;
    std::array<std::array<TexGen, 4>, 4> texgen{};                  // by stage and component
    std::array<bool, 4> texture_matrix{};

    uint32_t matrices() const { return skin == 0 ? 1 : skin <= 2 ? 2 : skin <= 4 ? 3 : 4; }
    bool last_weight_generated() const { return skin == 1 || skin == 3 || skin == 5; }
};

constexpr size_t kWordsOfFlags = 4;

// Without `attributes`, which the caller adds: a program's come from its words.
Flags flags_of(const KelvinState& state);
uint32_t attributes_read(const Flags& flags);                       // by the fixed function, at most
void append(const Flags& flags, Key& key);
Flags read_flags(const Key& key);

}  // namespace nue::legacy::xbox::gfx::vtx
