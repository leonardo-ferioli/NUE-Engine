#include "fragment/sampling.hpp"

#include "fragment/coordinates.hpp"
#include "fragment/layout.hpp"

namespace nue::legacy::xbox::gfx::frag {
namespace {

// The filter works on the 16-bit number, and its result is a whole one.
Val whole_word(Val v) { return round_down(v * 65535.0f + 0.5f); }

Val channels_of(Writer& w, Texels texels, Val v) {
    if (texels != Texels::Y16 && texels != Texels::YB16YA16) return v;
    const auto high = [](Val word) { return round_down(word * (1.0f / 256.0f)); };
    const auto low = [&](Val word) { return word - high(word) * 256.0f; };
    const Val r = whole_word(v[0]), one = w.c.number(255);
    const Val bytes = texels == Texels::Y16 ? join({one, high(r), low(r), one}) : [&] { const Val g = whole_word(v[1]); return join({low(g), high(r), low(r), high(g)}); }();
    return bytes * (1.0f / 255.0f);
}

// ---- texel by texel, for flat textures

struct Grid {
    Writer& w;
    uint32_t number;
    Val texel;                                                      // of the coordinates: whole numbers are the corners of texels
    Val inverse;                                                    // 1 over the size

    Grid(Writer& writer, uint32_t stage, Val at) : w(writer), number(stage) {
        const Val size = w.stage_row(stage, kStageSize);
        texel = at * pick(size, {0, 1});
        inverse = pick(size, {2, 3});
    }
    // The middle of a texel, by its corner.
    Val read(Val corner, float x, float y) { return w.sample(number, Shape::Flat, (corner + join({w.c.number(x + 0.5f), w.c.number(y + 0.5f)})) * inverse, true); }

    // The four texels of the linear filter, with their parts.
    template <class Use> void four(Use&& use) {
        const Val moved = texel - 0.5f, corner = round_down(moved), part = moved - corner, rest = -part + 1.0f;
        for (unsigned n = 0; n < 4; ++n) use(read(corner, float(n & 1), float(n >> 1)), (n & 1 ? part : rest)[0] * (n >> 1 ? part : rest)[1]);
    }
};

// ---- the colour key

Cond has_key_color(Writer& w, uint32_t number, const Texel& t) {
    const Val difference = absolute(unsigned_bytes(t) - w.stage_row(number, kStageKey)) * w.stage_row(number, kStageKeyWeight);
    return all_of(difference < 0.5f);
}
Val without_key_color(Writer& w, ColorKey mode, const Texel& t, Cond key) {
    if (mode == ColorKey::Off || mode == ColorKey::Kill) return t.raw;
    const auto zero = [&](unsigned channel) { return t.inverted >> channel & 1 ? 128.0f / 255.0f : 0.0f; };
    const Val none = w.c.numbers(zero(0), zero(1), zero(2), zero(3));
    return select(key, mode == ColorKey::All ? none : join({t.raw[0], t.raw[1], t.raw[2], none[3]}), t.raw);
}

// The key finds texels before the filter mixes them: a neighbour that has at least 1/256 of the result is enough to kill.
Val keyed_filter(Writer& w, const Stage& stage, uint32_t number, Val at) {
    Val sum;
    Grid(w, number, at).four([&](Val raw, Val part) {
        const Texel t{channels_of(w, stage.texels, raw), stage.inverted};
        const Cond key = has_key_color(w, number, t);
        if (stage.color_key == ColorKey::Kill) w.kill_if(key & (part >= 1.0f / 256.0f));
        const Val share = without_key_color(w, stage.color_key, t, key) * part;
        sum = sum.id ? sum + share : share;
    });
    return sum;
}

// ---- the kernels: around the texel that the coordinates lie in, wherever in it. Weights and places measured on the console

Val kernel_filter(Writer& w, const Stage& stage, uint32_t number, Val at) {
    Grid grid(w, number, at);
    const Val corner = round_down(grid.texel);
    Val sum = channels_of(w, stage.texels, grid.read(corner, 0, 0)) * (stage.kernel == Kernel::Gaussian ? 0.25f : 0.5f);
    const auto add = [&](int x, int y, float weight) { sum = sum + channels_of(w, stage.texels, grid.read(corner, float(x), float(y))) * weight; };
    if (stage.kernel == Kernel::Quincunx) {                         // one middle and four corners, moved by half a texel: the row above is not in it
        add(-1, 0, 0.125f); add(1, 0, 0.125f); add(-1, 1, 0.125f); add(1, 1, 0.125f);
        return sum;
    }
    for (int y = -1; y <= 1; ++y) for (int x = -1; x <= 1; ++x) if (x || y) add(x, y, x && y ? 1.0f / 16 : 1.0f / 8);
    return sum;
}

// ---- depth textures: 1 where the comparison holds and 0 where not, in all channels

Val compared(Writer& w, const Stage& stage, uint32_t number, Val at, Val reference) {
    Code& c = w.c;
    if (stage.compare == 0 || stage.compare == 7) return c.number(stage.compare ? 1.0f : 0.0f, 4);
    const Val maximum = w.stage_row(number, kStageNumbers)[2];
    const Val limited = least(greatest(reference, c.number(0)), maximum);
    const auto pass = [&](Val texel) {
        const Val depth = texel[0] * maximum;
        return select(compare(stage.compare, stage.texels == Texels::DepthFixed ? nearest(depth) : depth, limited), c.number(1), c.number(0));
    };
    Val sum;
    if (stage.four_texels) Grid(w, number, at).four([&](Val raw, Val part) { const Val share = pass(raw) * part; sum = sum.id ? sum + share : share; });
    else sum = pass(w.sample(number, stage.shape, at, true));
    return spread(sum, 4);
}

Val placed(Writer& w, const Stage& stage, uint32_t number, const Lookup& lookup) {
    const Val scale = pick(w.stage_row(number, kStageScale), {0, 1, 2}), offset = pick(w.stage_row(number, kStageOffset), {0, 1, 2});
    if (stage.shape == Shape::Cube) {
        const Val direction = lookup.direction ? cube_direction(lookup.at) : plane_on_cube(lookup.at);
        return stage.cube_border ? inside_border(direction, scale, offset) : direction;
    }
    const Val at = (lookup.direction ? cube_on_plane(lookup.at) : lookup.at) * scale + offset;
    return stage.shape == Shape::Flat ? pick(at, {0, 1}) : at;
}

}  // namespace

Texel read_texture(Writer& w, const Stage& stage, uint32_t number, const Lookup& lookup) {
    const Val at = placed(w, stage, number, lookup);
    if (stage.texels == Texels::DepthFixed || stage.texels == Texels::DepthFloat) return {compared(w, stage, number, at, lookup.reference), 0};
    if (stage.four_texels) return {keyed_filter(w, stage, number, at), stage.inverted};
    Texel t{stage.kernel != Kernel::None ? kernel_filter(w, stage, number, at) : channels_of(w, stage.texels, w.sample(number, stage.shape, at)), stage.inverted};
    if (stage.color_key != ColorKey::Off) {
        const Cond key = has_key_color(w, number, t);
        if (stage.color_key == ColorKey::Kill) w.kill_if(key);
        t.raw = without_key_color(w, stage.color_key, t, key);
    }
    return t;
}

}  // namespace nue::legacy::xbox::gfx::frag
