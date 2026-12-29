// What stands around a vertex program: attributes in the console's formats, and outputs that become a position, distances and what the fragment program reads.
#include "shaders/vertex/translator.hpp"

namespace nue::legacy::ps3::rsx::shaders::vertex {
using namespace spirv;

void Translator::fetch_attributes() {
    for (uint32_t n = 0; n < 16; ++n) {
        if (attribute_array_) w_.store(w_.at(Private, w_.floats(), attribute_array_, {w_.u32(n)}), fetch(n));
        else if (attributes_[n]) w_.store(attributes_[n], fetch(n));
    }
}

Id Translator::fetch(uint32_t n) {
    if (!(key_.inputs >> n & 1)) return resources_.uniform(Attributes, w_.u32(n));
    const bool raw = key_.formats[n] != 0;
    const Id type = raw ? w_.uints() : w_.floats(), variable = w_.global(Input, type);
    w_.decorate(variable, {DecLocation, n});
    shader_.inputs.push_back({"ATTRIBUTE", n, n, raw ? 1u : 3u, 15});
    const Id value = w_.load(type, variable);
    return raw ? decode_attribute(value, key_.formats[n]) : value;
}

// `words`: the bytes of the attribute as a little-endian machine loads them, up to four words.
Id Translator::decode_attribute(Id words, uint32_t format) {
    const uint32_t type = format & 15, count = format >> 4;
    const auto mask = [&](Id v, uint32_t bits) { return w_.pure(OpBitwiseAnd, w_.uints(), {v, w_.word(bits)}); };
    const auto right = [&](Id v, uint32_t n) { return w_.pure(OpShiftRightLogical, w_.uints(), {v, w_.word(n)}); };
    const auto left = [&](Id v, uint32_t n) { return w_.pure(OpShiftLeftLogical, w_.uints(), {v, w_.word(n)}); };
    const auto either = [&](Id a, Id b) { return w_.pure(OpBitwiseOr, w_.uints(), {a, b}); };
    // Signed fields: they are moved to the top, and come down with their sign.
    const auto down = [&](Id v, uint32_t n) { return w_.pure(OpConvertSToF, w_.floats(), {w_.pure(OpShiftRightArithmetic, w_.ints(), {w_.pure(OpBitcast, w_.ints(), {v}), w_.word(n)})}); };

    const Id pairs = either(left(mask(words, 0x00FF00FF), 8), mask(right(words, 8), 0x00FF00FF));
    const Id turned = either(left(pairs, 16), right(pairs, 16));         // as the console reads them: the first byte on top
    const auto halves = [&] {                                            // four fields of 16 bits, each on top
        const Id first = w_.shuffle(w_.uints(), turned, turned, 4, {0, 0, 1, 1});
        return w_.shuffle(w_.uints(), first, left(first, 16), 4, {0, 5, 2, 7});
    };
    const auto bytes = [&] {
        const Id all = w_.shuffle(w_.uints(), turned, turned, 4, {0, 0, 0, 0});
        const Id each = w_.pure(OpShiftRightLogical, w_.uints(), {all, w_.constant(OpConstantComposite, w_.uints(), {w_.u32(24), w_.u32(16), w_.u32(8), w_.u32(0)})});
        return w_.pure(OpConvertUToF, w_.floats(), {mask(each, 255)});
    };
    Id value = 0;
    uint32_t given = count;
    switch (type) {
        case 1: value = w_.divide(w_.add(w_.multiply(down(halves(), 16), w_.number(2)), w_.number(1)), w_.number(65535)); break;
        case 2: value = w_.from_bits(turned); break;
        case 3: {
            const Id low = w_.ext(GUnpackHalf2x16, w_.floats(2), {w_.extract(w_.t_uint(), turned, 0)}), high = w_.ext(GUnpackHalf2x16, w_.floats(2), {w_.extract(w_.t_uint(), turned, 1)});
            value = w_.shuffle(w_.floats(), low, high, 2, {1, 0, 3, 2});
            break;
        }
        case 4: value = w_.divide(bytes(), w_.number(255)); break;
        case 5: value = down(halves(), 16); break;
        case 6: {                                                        // x and y in 11 bits, z in 10, from the bottom up; as large as numbers of 16 bits whose low bits are 0
            const Id all = w_.shuffle(w_.uints(), turned, turned, 4, {0, 0, 0, 0});
            const Id top = w_.pure(OpShiftLeftLogical, w_.uints(), {all, w_.constant(OpConstantComposite, w_.uints(), {w_.u32(21), w_.u32(10), w_.u32(0), w_.u32(0)})});
            const Id fields = w_.pure(OpBitwiseAnd, w_.uints(), {top, w_.constant(OpConstantComposite, w_.uints(), {w_.u32(0xFFE00000), w_.u32(0xFFE00000), w_.u32(0xFFC00000), w_.u32(0)})});
            value = w_.divide(down(fields, 16), w_.number(32767));
            given = 3;
            break;
        }
        case 7: value = bytes(); break;
        default: fail("attribute format " + std::to_string(type));
    }
    if (given >= 4) return value;
    return w_.merge(w_.number(0, 0, 0, 1), value, (1u << given) - 1);
}

void Translator::hand_on() {
    const Id type = w_.floats(), clear = w_.number(0, 0, 0, 1);
    const auto result = [&](uint32_t n) { return outputs_.contains(n) ? w_.load(type, outputs_.at(n)) : clear; };
    const auto enabled = [&](uint32_t bit) { return (key_.output_mask >> bit & 1) != 0; };
    const auto varying = [&](uint32_t location, Id value) {
        const Id variable = w_.global(Output, type);
        w_.decorate(variable, {DecLocation, location});
        w_.store(variable, value);
    };
    const auto builtin = [&](uint32_t which, Id of) { const Id variable = w_.global(Output, of); w_.decorate(variable, {DecBuiltIn, which}); return variable; };

    // From the console's clip space, which its viewport registers turn into pixels and depths, to the host's.
    const Id p = result(0);
    const Id moved = w_.multiply(w_.swizzle(p, {3, 3, 3, 3}), resources_.uniform(PositionOffset));
    const Id position = builtin(BiPosition, type);
    w_.decorate(position, {DecInvariant});                               // passes that draw the same place again count on the same depth
    w_.store(position, w_.add(w_.multiply(p, resources_.uniform(PositionScale)), moved));

    const Id size = builtin(BiPointSize, w_.t_float());
    const Id given = w_.from_bits(w_.extract(w_.t_uint(), resources_.uniform(Singles), 0), 1);
    w_.store(size, enabled(5) && outputs_.contains(6) ? w_.part(result(6), 0) : given);

    // Planes 0-2 are y, z and w beside the fog, planes 3-5 those beside the point size.
    const bool clips = key_.output_mask >> 6 & 63;
    std::array<Id, 6> distances;
    distances.fill(w_.f32(1));
    for (uint32_t n = 0; clips && n < 6; ++n) {
        if (!enabled(6 + n)) continue;
        const Id scale = resources_.uniform(ClipScale, w_.u32(n / 4)), offset = resources_.uniform(ClipOffset, w_.u32(n / 4));
        distances[n] = w_.add(w_.multiply(w_.part(result(n < 3 ? 5 : 6), 1 + n % 3), w_.part(scale, n % 4), 1), w_.part(offset, n % 4), 1);
    }
    if (clips && !key_.clip_in_fragments) {
        w_.capability(CapClipDistance);
        const Id array = builtin(BiClipDistance, w_.t_array(w_.t_float(), 6));
        for (uint32_t n = 0; n < 6; ++n) w_.store(w_.at(Output, w_.t_float(), array, {w_.u32(n)}), distances[n]);
    }

    for (uint32_t n = 0; n < 4; ++n) varying(kVaryingFrontColor + n, enabled(n) ? result(1 + n) : clear);
    const Id fog = w_.part(enabled(4) ? result(5) : clear, 0);
    if (key_.clip_in_fragments) varying(kVaryingClip, w_.join(distances[3], distances[4], distances[5], w_.f32(0)));
    varying(kVaryingFog, key_.clip_in_fragments ? w_.join(fog, distances[0], distances[1], distances[2]) : w_.spread(fog));
    for (uint32_t n = 0; n < 8; ++n) varying(kVaryingCoordinate + n, enabled(14 + n) ? result(7 + n) : clear);
    varying(kVaryingCoordinate + 8, enabled(12) ? result(15) : clear);
    varying(kVaryingCoordinate + 9, enabled(13) ? result(6) : clear);    // it shares its register with the point size and planes 3-5
}

}  // namespace nue::legacy::ps3::rsx::shaders::vertex
