#include "fragment/flags.hpp"

namespace nue::legacy::xbox::gfx::frag {
namespace {

constexpr size_t kWordsOfFlags = 5;                                 // one, and one for each stage

// Fields into words and back, by the same list of fields.
struct Packer {
    Key& key;
    size_t at;
    unsigned used = 0;
    template <class T> void operator()(const T& value, unsigned bits) {
        if (used + bits > 32) { ++at; used = 0; }
        key[at] |= uint32_t(value) << used;
        used += bits;
    }
    void next_word() { ++at; used = 0; }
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
    void next_word() { ++at; used = 0; }
};
template <class F, class Visit> void each_field(F& f, Visit&& field) {
    field(f.two_sided, 1); field(f.flat, 1); field(f.fog, 2); field(f.alpha_test, 3); field(f.depth_is_w, 1); field(f.depth_float, 1);
    for (auto& s : f.stage) field(s.cube_border, 1);
    for (auto& s : f.stage) {
        field.next_word();
        field(s.program, 5); field(s.shape, 2); field(s.texels, 3); field(s.dot_mapping, 3); field(s.source, 2); field(s.signs, 4); field(s.inverted, 4);
        field(s.color_key, 2); field(s.alpha_kill, 1); field(s.four_texels, 1); field(s.kernel, 2); field(s.compare, 3);                // 32
    }
}

Program program_of(const KelvinState& s, uint32_t stage) {
    const uint32_t number = s.bits(kStagePrograms, 5 * stage, 5);
    // A stage that is off gives (0, 0, 0, 1) whatever its program is, also when the program needs no texture.
    if (number > uint32_t(Program::DotReflectConstant) || !(s.texture(stage, kTextureControl0) >> 30 & 1)) return Program::None;
    return can_stand(Program(number), stage) ? Program(number) : Program::None;
}

// Stage 1 reads stage 0. The others say what they read; what does not come before them cannot be read, and stage 0 stands in for it.
uint8_t source_of(const KelvinState& s, uint32_t stage) {
    const uint32_t source = stage < 2 ? 0 : s.bits(kStageInputs, 4 * stage + 8, 4);
    return uint8_t(source < stage ? source : 0);
}

// Codes of the filter word: 1 nearest and 2 linear on level 0, 3 to 6 with levels (the linear ones are even), 7 the kernel. To magnify: 1, 2, and 4 for the kernel.
void put_filter(const KelvinState& s, uint32_t n, Stage& stage) {
    const uint32_t word = s.texture(n, kTextureFilter), smaller = word >> 16 & 63, larger = word >> 24 & 15;
    if (stage.shape != Shape::Flat) return;
    const bool depth = stage.texels == Texels::DepthFixed || stage.texels == Texels::DepthFloat;
    const bool linear = larger == 2 || smaller == 2 || smaller == 4 || smaller == 6;
    if (depth) { stage.four_texels = linear && stage.compare != 0 && stage.compare != 7; return; }
    if (smaller == 7 || larger == 4) {
        const uint32_t kernel = word >> 13 & 7;
        stage.kernel = kernel == 2 ? Kernel::Gaussian : Kernel::Quincunx;
        return;
    }
    // With levels the sampler does the filter, and the key is compared with what comes out of it.
    stage.four_texels = stage.color_key != ColorKey::Off && linear && smaller <= 2;
}

Stage stage_of(const KelvinState& s, uint32_t n) {
    Stage stage;
    stage.program = program_of(s, n);
    if (reads_source(stage.program)) stage.source = source_of(s, n);
    if (makes_dot(stage.program)) stage.dot_mapping = uint8_t(s.bits(kDotMapping, 4 * n - 4, 3));
    if (!samples(stage.program)) return stage;
    const TextureView view = texture_view(s, n);
    const uint32_t control = s.texture(n, kTextureControl0);
    stage.shape = view.shape;
    stage.texels = view.texels;
    stage.alpha_kill = control >> 2 & 1;
    stage.cube_border = view.shape == Shape::Cube && has_border(s, n);
    if (view.texels == Texels::DepthFixed || view.texels == Texels::DepthFloat) {
        stage.compare = uint8_t(s.get(kShadowFunction) & 7);
    } else {
        stage.signs = uint8_t(signed_channels(s, n));
        stage.inverted = view.inverted;
        stage.color_key = ColorKey(control & 3);
    }
    put_filter(s, n, stage);
    return stage;
}

FogCurve fog_curve(uint32_t mode) {
    switch (mode) {
        case 0x0800: return FogCurve::Exp;
        case 0x0802: return FogCurve::ExpAbsolute;
        case 0x0801: case 0x0803: return FogCurve::Exp2;
        default: return FogCurve::Vertex;                           // a line between two vertices is a line
    }
}

}  // namespace

bool can_stand(Program program, uint32_t stage) {
    switch (program) {
        case Program::Bump: case Program::BumpLuminance: case Program::DependentAlphaRed: case Program::DependentGreenBlue: return stage >= 1;
        case Program::Brdf: case Program::DotFlat: case Program::DotDepth: return stage >= 2;
        case Program::DotProduct: return stage == 1 || stage == 2;
        case Program::DotReflectDiffuse: return stage == 2;
        case Program::DotReflectSpecular: case Program::DotVolume: case Program::DotCube: case Program::DotReflectConstant: return stage == 3;
        default: return true;
    }
}
bool samples(Program program) {
    switch (program) {
        case Program::None: case Program::PassThrough: case Program::ClipPlane: case Program::DotDepth: case Program::DotProduct: return false;
        default: return true;
    }
}
bool makes_dot(Program program) {
    switch (program) {
        case Program::DotFlat: case Program::DotDepth: case Program::DotReflectDiffuse: case Program::DotReflectSpecular: case Program::DotVolume: case Program::DotCube:
        case Program::DotProduct: case Program::DotReflectConstant: return true;
        default: return false;
    }
}
bool reads_source(Program program) {
    return makes_dot(program) || program == Program::Bump || program == Program::BumpLuminance || program == Program::DependentAlphaRed || program == Program::DependentGreenBlue;
}

Flags flags_of(const KelvinState& s) {
    Flags f;
    for (uint32_t n = 0; n < 4; ++n) f.stage[n] = stage_of(s, n);
    // The diffuse reflection has its third row in the stage after it, whatever that one's own program is.
    if (f.stage[2].program == Program::DotReflectDiffuse) {
        f.stage[3].dot_mapping = uint8_t(s.bits(kDotMapping, 8, 3));
        if (!reads_source(f.stage[3].program)) f.stage[3].source = source_of(s, 3);
    }

    f.combiners = combiner_words(s);
    if (reads(f.combiners, kRegDiffuse) || reads(f.combiners, kRegSpecular)) {
        f.two_sided = s.on(kTwoSidedLighting);
        f.flat = s.get(kShadeMode) == 0x1D00;
    }
    if (s.on(kFogEnable) && reads_alpha(f.combiners, kRegFog)) f.fog = fog_curve(s.get(kFogMode));
    if (s.on(kAlphaTestEnable)) f.alpha_test = uint8_t(s.get(kAlphaFunction) & 7);
    f.depth_is_w = s.bits(kControl0, 16, 1) && !f.dot_depth();
    f.depth_float = f.writes_depth() && s.bits(kControl0, 12, 1);
    return f;
}

void append(const Flags& flags, Key& key) {
    const size_t at = key.size();
    key.resize(at + kWordsOfFlags, 0);
    each_field(flags, Packer{key, at});
    append(flags.combiners, key);
}
Flags read_flags(const Key& key) {
    Flags f;
    if (key.size() <= kWordsOfFlags) return f;
    each_field(f, Unpacker{key, 0});
    // A key may come from a file: what no state gives would read a stage that has not run.
    for (uint32_t n = 0; n < 4; ++n) {
        Stage& s = f.stage[n];
        if (!can_stand(s.program, n)) s.program = Program::None;
        if (s.source >= n) s.source = 0;
    }
    f.combiners = read_combiner_words(key, kWordsOfFlags);
    return f;
}

}  // namespace nue::legacy::xbox::gfx::frag
