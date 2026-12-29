#include "vertex/flags.hpp"

namespace nue::legacy::xbox::gfx::vtx {
namespace {

Fog fog_mode(uint32_t value) {
    switch (value) {
        case 0x2601: return Fog::Linear;
        case 0x0800: return Fog::Exp;
        case 0x0801: return Fog::Exp2;
        case 0x0802: return Fog::ExpAbsolute;
        case 0x0803: return Fog::Exp2Absolute;
        case 0x0804: return Fog::LinearAbsolute;
        default: return Fog::Off;
    }
}
FogFrom fog_source(uint32_t value) {
    switch (value) {
        case 0: return FogFrom::SpecularAlpha;
        case 1: return FogFrom::Radial;
        case 2: return FogFrom::Planar;
        case 3: return FogFrom::PlanarAbsolute;
        default: return FogFrom::Coordinate;                        // 6
    }
}
// S and T know every mode, R all but the sphere, Q the two linear ones. The chip has no answer for the others: they keep the vertex's coordinate.
TexGen texgen_mode(uint32_t value, uint32_t component) {
    switch (value) {
        case 0x2400: return TexGen::EyeLinear;
        case 0x2401: return TexGen::ObjectLinear;
        case 0x2402: return component < 2 ? TexGen::Sphere : TexGen::Off;
        case 0x8511: return component < 3 ? TexGen::Normal : TexGen::Off;
        case 0x8512: return component < 3 ? TexGen::Reflection : TexGen::Off;
        default: return TexGen::Off;
    }
}
Source source(uint32_t bits) { return bits == 1 ? Source::Diffuse : bits == 2 ? Source::Specular : Source::Material; }
Materials materials(uint32_t bits) { return {source(bits & 3), source(bits >> 2 & 3), source(bits >> 4 & 3), source(bits >> 6 & 3)}; }

// Fields into words and back, by the same list of fields.
struct Packer {
    Key& key;
    size_t at;
    unsigned used = 0;
    template <class T> void operator()(T& value, unsigned bits) {
        if (used + bits > 32) { ++at; used = 0; }
        key[at] |= uint32_t(value) << used;
        used += bits;
    }
};
struct Unpacker {
    const Key& key;
    size_t at;
    unsigned used = 0;
    template <class T> void operator()(T& value, unsigned bits) {
        if (used + bits > 32) { ++at; used = 0; }
        value = T(key[at] >> used & ((1u << bits) - 1));
        used += bits;
    }
};
template <class F, class Visit> void each_field(F& f, Visit&& field) {
    field(f.attributes, 16);
    field(f.program, 1); field(f.specular, 1); field(f.specular_alpha, 1); field(f.point_parameters, 1); field(f.fog, 3);
    field(f.fog_from, 3); field(f.skin, 3); field(f.normalize, 1); field(f.infinite_viewer, 1);     // 31
    field(f.lighting, 1); field(f.two_sided, 1); field(f.separate_specular, 1); field(f.local_eye, 1);
    for (auto& light : f.lights) field(light, 2);
    for (auto* m : {&f.front, &f.back}) { field(m->emission, 2); field(m->ambient, 2); field(m->diffuse, 2); field(m->specular, 2); }
    for (auto& stage : f.texgen) for (auto& component : stage) field(component, 3);
    for (auto& on : f.texture_matrix) field(on, 1);
}

}  // namespace

Flags flags_of(const KelvinState& s) {
    Flags f;
    f.program = s.uses_program();
    f.specular = s.on(kSpecularEnable);
    f.specular_alpha = f.specular && s.bits(kLightControl, 17, 1);
    f.point_parameters = s.on(kPointParametersEnable);
    f.fog = s.on(kFogEnable) ? fog_mode(s.get(kFogMode)) : Fog::Off;
    if (f.program) return f;

    if (f.fog != Fog::Off) f.fog_from = fog_source(s.get(kFogSource));
    f.skin = uint8_t(s.get(kSkinMode) <= 6 ? s.get(kSkinMode) : 0);
    f.normalize = s.on(kNormalize);
    f.separate_specular = f.specular && s.bits(kLightControl, 0, 1);
    f.two_sided = s.on(kTwoSidedLighting);
    f.lighting = s.on(kLightingEnable);
    if (f.lighting) {
        f.local_eye = s.bits(kLightControl, 16, 1) != 0;
        for (uint32_t n = 0; n < 8; ++n) f.lights[n] = Light(s.bits(kLightMask, 2 * n, 2));
        f.front = materials(s.get(kColorMaterial) & 0xFF);
        if (f.two_sided) f.back = materials(s.get(kColorMaterial) >> 8 & 0xFF);
    }
    bool view = false;
    for (uint32_t stage = 0; stage < 4; ++stage) {
        for (uint32_t c = 0; c < 4; ++c) {
            f.texgen[stage][c] = texgen_mode(s.get(kTexGen + 0x10 * stage + 4 * c), c);
            view = view || f.texgen[stage][c] == TexGen::Sphere || f.texgen[stage][c] == TexGen::Reflection;
        }
        f.texture_matrix[stage] = s.on(kTextureMatrixEnable + 4 * stage);
    }
    f.infinite_viewer = view && s.on(kTexGenView);
    return f;
}

uint32_t attributes_read(const Flags& f) {
    uint32_t read = 1u << 0 | 1u << 3 | 1u << 4;                    // position and both colours
    if (f.skin) read |= 1u << 1;
    if (f.lighting) read |= 1u << 2;
    if (f.fog != Fog::Off && f.fog_from == FogFrom::Coordinate) read |= 1u << 5;
    if (!f.two_sided) read |= 1u << 7 | 1u << 8;                    // the back colours pass through
    for (uint32_t stage = 0; stage < 4; ++stage) {
        for (const TexGen mode : f.texgen[stage]) {
            if (mode == TexGen::Off) read |= 1u << (9 + stage);
            else if (mode >= TexGen::Sphere) read |= 1u << 2;
        }
    }
    return read;
}

void append(const Flags& flags, Key& key) {
    const size_t at = key.size();
    key.resize(at + kWordsOfFlags, 0);
    each_field(flags, Packer{key, at});
}
Flags read_flags(const Key& key) {
    Flags f;
    if (key.size() >= kWordsOfFlags) each_field(f, Unpacker{key, 0});
    return f;
}

}  // namespace nue::legacy::xbox::gfx::vtx
