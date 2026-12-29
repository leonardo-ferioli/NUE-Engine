// What a pixel program starts with: interpolated parameters from R0 on, and the position, the side of the triangle and the place in a point in the registers that SPI_PS_IN_CONTROL
// names.
#include "shaders/spirv/translator.hpp"

namespace nue::legacy::wiiu::latte::translation {

namespace {
// SPI_PS_INPUT_CNTL_n
constexpr uint32_t kFlat = 1u << 10, kCentroid = 1u << 11, kLinear = 1u << 12, kPointTexture = 1u << 17, kSample = 1u << 18;
}

// The place of a parameter is the first byte of SPI_VS_OUT_ID that has its semantic.
std::optional<uint32_t> Translator::parameter_of(uint32_t semantic) const {
    if (semantic == 0xFF) return std::nullopt;
    for (uint32_t p = 0; p < 32; ++p) if ((key_.outputs[p / 4] >> (p % 4 * 8) & 0xFF) == semantic) return p;
    return std::nullopt;
}

Four Translator::point_coordinate() {
    Module& m = c_.m;
    const Id at = m.op_id(OpLoad, c_.vec(c_.t_f, 2), {builtin(Input, BiPointCoord, c_.vec(c_.t_f, 2))});
    const Id s = m.extract(c_.t_f, at, 0), down = m.extract(c_.t_f, at, 1);
    const uint32_t control = key_.interpolation;
    const Id t = control >> 14 & 1 ? c_.op_f(OpFSub, c_.f(1), down) : down;            // PNT_SPRITE_TOP_1
    Four v{};
    for (uint32_t n = 0; n < 4; ++n) {
        switch (control >> (2 + n * 3) & 7) {
            case 0: v[n] = c_.u(0); break;
            case 1: v[n] = c_.u(0x3F800000); break;
            case 2: v[n] = c_.f_bits(s); break;
            case 3: v[n] = c_.f_bits(t); break;
            default: v[n] = 0; break;                      // keeps the parameter
        }
    }
    return v;
}

Four Translator::interpolant(uint32_t location, uint32_t control) {
    Module& m = c_.m;
    if (!(key_.interpolation & 1)) control &= ~kFlat;      // FLAT_SHADE_ENA
    const uint32_t way = control & (kFlat | kCentroid | kLinear | kSample);
    auto& [variable, first_way] = inputs_[location];
    if (!variable) {
        first_way = way;
        variable = m.global(Input, c_.vec(c_.t_f, 4));
        m.decorate(variable, {DecLocation, location});
        if (way & kFlat) m.decorate(variable, {DecFlat});
        else {
            if (way & kLinear) m.decorate(variable, {DecNoPerspective});
            if (way & kSample) { m.decorate(variable, {DecSample}); m.capability(CapSampleRateShading); }
            else if (way & kCentroid) m.decorate(variable, {DecCentroid});
        }
    } else if (first_way != way) {
        stop("parameter %u is interpolated in two ways", location);
    }
    const Id all = m.op_id(OpLoad, c_.vec(c_.t_f, 4), {variable});
    Four v{};
    for (uint32_t n = 0; n < 4; ++n) v[n] = c_.f_bits(m.extract(c_.t_f, all, n));
    return v;
}

void Translator::interpolants(uint32_t count) {
    static constexpr uint8_t kDefaults[4] = {0b0000, 0b1000, 0b0111, 0b1111};           // DEFAULT_VAL: which of x, y, z, w are 1
    const uint32_t control_0 = key_.input_control[0];
    const uint32_t position = control_0 >> 8 & 1 ? control_0 >> 10 & 31 : 0xFF;
    const bool sprites = is_points() && (key_.interpolation >> 1 & 1);
    Four point{};
    for (uint32_t n = 0; n < count; ++n) {
        if (n == position) continue;
        const uint32_t control = key_.semantics[n];
        Four v{};
        if (const auto p = parameter_of(control & 0xFF)) v = interpolant(*p, control);
        else for (uint32_t k = 0; k < 4; ++k) v[k] = c_.u(kDefaults[control >> 8 & 3] >> k & 1 ? 0x3F800000 : 0);
        if (sprites && (control & kPointTexture)) {
            if (!point[0] && !point[1] && !point[2] && !point[3]) point = point_coordinate();
            for (uint32_t k = 0; k < 4; ++k) if (point[k]) v[k] = point[k];
        }
        for (uint32_t k = 0; k < 4; ++k) write_register(n, k, v[k]);
    }
}

void Translator::pixel_begin() {
    Module& m = c_.m;
    m.execution_mode({7});                                 // OriginUpperLeft
    const uint32_t control_0 = key_.input_control[0], control_1 = key_.input_control[1];
    if (control_1 & 1) stop("the program asks for the number of its pixel (GEN_INDEX_PIX)");
    if (control_1 >> 24 & 1) stop("the program asks for its position in whole numbers (FIXED_PT_POSITION)");
    interpolants(std::min(control_0 & 63, 32u));
    if (control_0 >> 8 & 1) {
        // The console gives w itself where a graphics card gives 1 / w, and counts its own pixels whatever the size of the picture is.
        const Id at = m.op_id(OpLoad, c_.vec(c_.t_f, 4), {builtin(Input, BiFragCoord, c_.vec(c_.t_f, 4))});
        const uint32_t target = control_0 >> 10 & 31;
        for (uint32_t n = 0; n < 4; ++n) {
            Id v = m.extract(c_.t_f, at, n);
            if (n < 2) v = c_.op_f(OpFMul, v, c_.as_f(layer(4 + n)));
            if (n == 3) v = c_.op_f(OpFDiv, c_.f(1), v);
            write_register(target, n, c_.f_bits(v));
        }
    }
    if (control_0 >> 15 & 15) {                            // PARAM_GEN: the place in a point, whatever is drawn
        const Id at = m.op_id(OpLoad, c_.vec(c_.t_f, 2), {builtin(Input, BiPointCoord, c_.vec(c_.t_f, 2))});
        for (uint32_t n = 0; n < 4; ++n) write_register(control_0 >> 19 & 127, n, c_.f_bits(m.extract(c_.t_f, at, n & 1)));
    }
    if (control_1 >> 8 & 1) {
        const Id front = m.op_id(OpLoad, c_.t_b, {builtin(Input, BiFrontFacing, c_.t_b)});
        const bool whole = control_1 >> 11 & 1;            // FRONT_FACE_ALL_BITS: 1 or 0 as whole numbers. Without it the sign says it
        write_register(control_1 >> 12 & 31, control_1 >> 9 & 3, whole ? c_.select_u(front, c_.u(1), c_.u(0)) : c_.select_u(front, c_.u(0x3F800000), c_.u(0xBF800000)));
    }
}

}  // namespace nue::legacy::wiiu::latte::translation
