// What of the transform unit's state changes the vertex shader's code. Bits that make no difference are 0, so that states that draw alike have the same key.
#include "nue_legacy/dol/gfx/shader.hpp"
#include "shaders/fields.hpp"
#include "shaders/note.hpp"

#include <algorithm>

namespace nue::legacy::dol::gx {
using namespace shaders;

uint32_t drawn_attributes(const State& state, uint32_t format) {
    const uint32_t low = state.descriptor_low, high = state.descriptor_high;
    uint32_t out = 0;
    if (bits(low, 11, 2)) out |= bits(state.format_a[format & 7], 9, 1) ? kHasNormal | kHasTangents : uint32_t(kHasNormal);
    if (bits(low, 13, 2)) out |= kHasColor0;
    if (bits(low, 15, 2)) out |= kHasColor1;
    for (uint32_t n = 0; n < 8; ++n)
        if (bits(high, 2 * n, 2)) out |= kHasTexture0 << n;
    return out;
}

static Channel light_key(Channel c) {
    if (c.lit && c.lights) {
        if (c.diffuse == 3) c.diffuse = 2;
        if (c.attenuation == 2) c.attenuation = 0;                  // both: the light is the same everywhere
    } else c.diffuse = c.attenuation = 0;
    if (!c.lit) c.vertex_ambient = false, c.lights = 0;
    return c;
}

// The attribute that a source row reads; 0 for the position, which is always there.
static uint32_t source_attribute(uint32_t source) {
    return source == 1 ? kHasNormal : source == 3 || source == 4 ? kHasTangents : source > 4 && source < 13 ? kHasTexture0 << (source - 5) : 0u;
}

static Texgen texgen_key(Texgen t, uint32_t attributes) {
    if (t.type == 1) return {0, 0, 1, 0, t.emboss_source, t.emboss_light};
    if (t.type == 2 || t.type == 3) return {0, 0, t.type, 0, 0, 0};
    const uint32_t needed = source_attribute(t.source);
    if (t.source > 12 || (attributes & needed) != needed) t.source = 2;     // nothing to read there: (0, 0, 1, 1)
    if (t.source == 2 || t.source > 4) t.three = 0;                         // the third number is 1 anyway
    return {t.projected, t.three, 0, t.source, 0, 0};
}

VertexKey vertex_key(const State& state, uint32_t attributes) {
    VertexKey key;
    key.color_count = std::min(bits(state.xf_register(0x1009), 0, 2), 2u);
    key.texgen_count = std::min(bits(state.xf_register(0x103F), 0, 4), 8u);
    key.passed = coordinate_count(state.bp[0x00]);

    bool colors[2] = {key.color_count > 0, key.color_count > 1}, alphas[2] = {colors[0], colors[1]};
    const bool dual = bits(state.xf_register(0x1012), 0, 1);
    for (uint32_t n = 0; n < key.texgen_count; ++n) {
        const uint32_t raw = state.xf_register(0x1040 + n);
        const Texgen asked = texgen(raw), t = texgen_key(asked, attributes);
        key.texgen[n] = packed(t);
        if (t.type == 2 || t.type == 3) colors[t.type - 2] = true;          // lit, though TEV may not see it
        if (t.type) continue;
        if (asked.type > 3 || asked.source == 2 || asked.source > 12) note(Note::SourceRow, raw);
        if (!dual) continue;
        const uint32_t post = state.xf_register(0x1050 + n);
        key.post[n] = post_row(post) | uint32_t(post_normalizes(post)) << 8;
        key.dual = true;
    }

    bool vertex_colors = false;
    for (uint32_t c = 0; c < 2; ++c) {
        for (uint32_t part = 0; part < 2; ++part) {                 // the colour, then its alpha
            if (!(part ? alphas : colors)[c]) continue;
            const uint32_t raw = state.xf_register(0x100E + c + 2 * part);
            const Channel l = light_key(channel(raw));
            if (l.lit && l.lights && channel(raw).diffuse == 3) note(Note::DiffuseFunction, raw);
            key.channel[c + 2 * part] = packed(l);
            vertex_colors |= l.vertex_material || l.vertex_ambient;
        }
    }
    // Channel 0 takes the second colour when there is no first one, channel 1 needs both: so both are asked about, but for the second when nothing looks at it.
    if (vertex_colors) key.attributes = attributes & (kHasColor0 | kHasColor1);
    const bool second = bits(key.channel[1] | key.channel[3], 0, 1) || bits(key.channel[1] | key.channel[3], 6, 1);
    if (key.attributes & kHasColor0 && !second) key.attributes = kHasColor0;
    return key;
}

}  // namespace nue::legacy::dol::gx
