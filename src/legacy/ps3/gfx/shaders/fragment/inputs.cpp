// What a program reads as f[...]: the place of the pixel, colours, fog, ten coordinates, the side of the triangle.
#include "shaders/fragment/translator.hpp"

namespace nue::legacy::ps3::rsx::shaders::fragment {
using namespace spirv;

Id Translator::varying(uint32_t location) {
    Id& variable = varyings_[location];
    if (!variable) {
        variable = w_.global(Input, w_.floats());
        w_.decorate(variable, {DecLocation, location});
        if (key_.flat && location < kVaryingFog) w_.decorate(variable, {DecFlat});
        if (location >= kVaryingCoordinate && location < kVaryingClip && (key_.centroid >> (location - kVaryingCoordinate) & 1)) w_.decorate(variable, {DecCentroid});
    }
    return w_.load(w_.floats(), variable);
}

Id Translator::builtin(uint32_t which, Id type) {
    Id& variable = builtins_[which];
    if (!variable) {
        variable = w_.global(Input, type);
        w_.decorate(variable, {DecBuiltIn, which});
    }
    return w_.load(type, variable);
}

Id Translator::input(const Instruction& in) {
    if (in.indexed) return chosen_coordinate(in);
    const Id type = w_.floats();
    Id v = 0;
    switch (in.input) {
        case 0: {                                                         // the pixel as the console counts them: the caller says how its picture lies in the host's
            const Id place = builtin(BiFragCoord, type), window = resources_.uniform(Window);
            const Id moved = w_.add(w_.multiply(place, w_.swizzle(window, {0, 1, 0, 0})), w_.swizzle(window, {2, 3, 0, 0}));
            return w_.merge(place, moved, 3);
        }
        case 1: case 2: v = color(in.input - 1u); break;
        case 3: v = fog(); break;
        case 14: return w_.spread(w_.choose(builtin(BiFrontFacing, w_.t_bool()), w_.f32(1), w_.f32(-1), 1));
        case 15: fail("input 15 in slot " + std::to_string(in.slot));
        default: v = coordinate(in.input - 4u); break;
    }
    return in.no_perspective ? w_.multiply(v, w_.spread(w_.part(builtin(BiFragCoord, type), 3))) : v;
}

Id Translator::color(uint32_t n) {
    Id v = varying(kVaryingFrontColor + n);
    if (key_.two_sided) v = w_.choose(w_.spread_bool(builtin(BiFrontFacing, w_.t_bool())), v, varying(kVaryingBackColor + n));
    return saturate(w_, v);
}

// x is what the vertex program wrote, y what the fog unit makes of it: how much of the pixel's own colour is left.
Id Translator::fog() {
    const Id zero = w_.f32(0), distance = w_.part(varying(kVaryingFog), 0);
    if (!key_.fog) return w_.join(distance, w_.f32(1), zero, zero);
    uint32_t curve = 0;                                                   // 0 a line, 1 e^x, 2 e^(-x * x)
    bool either_side = false;
    switch (key_.fog) {
        case 0x2601: break;
        case 0x0800: curve = 1; break;
        case 0x0801: curve = 2; break;
        case 0x0802: curve = 1; either_side = true; break;
        case 0x0803: curve = 2; either_side = true; break;
        case 0x0804: either_side = true; break;
        default: fail("fog mode " + std::to_string(key_.fog));
    }
    const Id values = resources_.uniform(Fog), at = either_side ? w_.absolute(distance, 1) : distance;
    const Id sum = w_.add(w_.multiply(w_.part(values, 1), at, 1), w_.part(values, 0), 1);
    Id factor = 0;
    if (curve == 0) factor = w_.subtract(sum, w_.f32(1), 1);
    else {
        const Id moved = w_.multiply(w_.subtract(sum, w_.f32(1.5f), 1), w_.f32(curve == 1 ? 11.084f : 4.709f), 1);
        factor = w_.ext(GExp, w_.t_float(), {curve == 1 ? moved : w_.negate(w_.multiply(moved, moved, 1), 1)});
    }
    return w_.join(distance, saturate(w_, factor, 1), zero, zero);
}

Id Translator::coordinate(uint32_t n) {
    const Id zero = w_.f32(0), one = w_.f32(1);
    const bool plane = key_.plane_coordinates >> n & 1;
    const auto depth = [&] { return w_.divide(one, w_.part(builtin(BiFragCoord, w_.floats()), 3), 1); };
    if ((key_.point_sprites & 1) && (key_.point_sprites >> (8 + n) & 1)) {
        const Id inside = builtin(BiPointCoord, w_.floats(2));
        return w_.join(w_.extract(w_.t_float(), inside, 0), w_.extract(w_.t_float(), inside, 1), plane ? zero : one, plane ? depth() : zero);
    }
    const Id v = varying(kVaryingCoordinate + n);
    return plane ? w_.join(w_.part(v, 0), w_.part(v, 1), zero, depth()) : v;
}

// f[TEX(aL + displacement)]. Behind the ten there is nothing: 0.
Id Translator::chosen_coordinate(const Instruction& in) {
    if (!counter_) counter_ = w_.register_of(w_.t_int());
    const Id index = w_.pure(OpIAdd, w_.t_int(), {w_.load(w_.t_int(), counter_), w_.i32(in.displacement)});
    Id v = w_.number(0);
    for (uint32_t n = 0; n < 10; ++n) v = w_.choose(w_.spread_bool(w_.pure(OpIEqual, w_.t_bool(), {index, w_.i32(int32_t(n))})), coordinate(n), v);
    return in.no_perspective ? w_.multiply(v, w_.spread(w_.part(builtin(BiFragCoord, w_.floats()), 3))) : v;
}

}  // namespace nue::legacy::ps3::rsx::shaders::fragment
