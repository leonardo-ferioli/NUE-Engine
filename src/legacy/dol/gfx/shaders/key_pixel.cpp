// What of the pixel's state changes the pixel shader's code. Registers of stages that are off, and fields that no stage reads, become 0.
#include "nue_legacy/dol/gfx/shader.hpp"
#include "shaders/fields.hpp"
#include "shaders/note.hpp"

#include <algorithm>

namespace nue::legacy::dol::gx {
using namespace shaders;

// Tests whose outcome is known, or depends on one comparison, are written in one way. The references stay where they are: they are uniforms.
static uint32_t alpha_test_key(uint32_t bp) {
    AlphaTest t = alpha_test(bp);
    const auto constant = [](uint32_t f) { return f == kNever || f == kAlways; };
    const auto opposite = [](uint32_t f) { return 7 - f; };                         // never and always, < and >=, == and !=, <= and >
    const auto outcome = [&](bool a, bool b) { return t.logic == 0 ? a && b : t.logic == 1 ? a || b : (a != b) == (t.logic == 2); };
    if (!constant(t.first) && !constant(t.second)) return packed(t);
    if (constant(t.first) && constant(t.second)) return outcome(t.first == kAlways, t.second == kAlways) ? kPasses : kFails;
    const bool known = (constant(t.first) ? t.first : t.second) == kAlways;
    uint32_t& open = constant(t.first) ? t.second : t.first;
    uint32_t& closed = constant(t.first) ? t.first : t.second;
    // With the one side known, the outcome when the other is false, and when it is true
    const bool if_false = outcome(known, false), if_true = outcome(known, true);
    if (if_false == if_true) return if_true ? kPasses : kFails;
    if (if_false) open = opposite(open);
    closed = kAlways;
    t.logic = 0;
    return packed(t);
}

static uint32_t fog_key(const State& state) {
    const uint32_t bp = state.bp[0xF1];
    uint32_t type = fog_type(bp);
    if (!type) return 0;
    if (type == 1 || type == 3) note(Note::FogType, bp), type = 2;
    return type << 21 | uint32_t(fog_orthographic(bp)) << 20 | (bits(state.bp[0xE8], 10, 1) ? kFogAdjusted : 0u);
}

PixelKey pixel_key(const State& state) {
    const auto& bp = state.bp;
    PixelKey key;
    const uint32_t stages = stage_count(bp[0x00]), coordinates = coordinate_count(bp[0x00]), lookups = indirect_count(bp[0x00]);
    if (bits(bp[0x00], 19, 1)) note(Note::ZFreeze, bp[0x00]);
    std::array<uint32_t, 8> orders, konst;
    for (uint32_t i = 0; i < 8; ++i) orders[i] = bp[0x28 + i], konst[i] = bp[0xF6 + i];

    // ---- the end of the pixel: it says whether the last texel is read as a depth
    key.alpha_test = alpha_test_key(bp[0xF3]);
    key.fog = fog_key(state);
    const bool depth_test = bits(bp[0x40], 0, 1), depth_write = depth_test && bits(bp[0x40], 4, 1), early = bits(bp[0x43], 6, 1);
    if (bits(bp[0xF5], 2, 2) == 3) note(Note::DepthOperation, bp[0xF5]);
    const uint32_t z_operation = std::min(bits(bp[0xF5], 2, 2), 2u);
    const bool z_written = z_operation && depth_test && !early;                     // tested before the texture is read, the depth stays the triangle's
    if (z_operation && (z_written || key.fog)) key.z_texture = bits(bp[0xF5], 0, 2) | z_operation << 2 | (z_written ? kZWritten : 0u);
    key.early_depth = early && depth_write && key.alpha_test != kPasses;            // without a write, or with nothing thrown away, the order is all the same
    if (bits(bp[0x43], 0, 3) == 2) note(Note::PixelFormat, bp[0x43]);
    const bool alpha_channel = bits(bp[0x43], 0, 3) == 1;                           // RGBA6 is the only format of the frame buffer that has one
    if (alpha_channel) key.pixel_format = kSixBits | (bits(bp[0x41], 2, 1) ? kDithered : 0u);
    if (alpha_channel && bits(bp[0x42], 8, 1) && bits(bp[0x41], 4, 1)) {
        const auto by_alpha = [](uint32_t factor) { return factor == 4 || factor == 5; };
        const bool blends = bits(bp[0x41], 0, 1) && !bits(bp[0x41], 11, 1);         // the difference takes no factors
        key.destination_alpha = blends && (by_alpha(bits(bp[0x41], 5, 3)) || by_alpha(bits(bp[0x41], 8, 3))) ? 2 : 1;
    }

    // ---- the stages, from the last to the first: whether a coordinate matters depends on the stage after it, which may add to it
    int z_source = -1;                                                              // the last stage that reads a texture
    for (uint32_t n = 0; n < stages; ++n)
        if (stage_order(orders, n).enable && coordinates) z_source = int(n);
    uint32_t used_coordinates = 0, used_lookups = 0;                                // counts
    const auto coordinate = [&](uint32_t c) {
        c = c < coordinates ? c : 0;                                                // one that is not there: the console takes the first
        if (coordinates) used_coordinates = std::max(used_coordinates, c + 1);
        return c;
    };
    std::array<Indirect, 16> indirect{};
    std::array<Order, 16> order{};
    bool next_adds = false;                                                         // the stage after this one needs this one's coordinate
    for (uint32_t n = stages; n-- > 0;) {
        key.color[n] = bp[0xC0 + 2 * n] & 0xFFFFFF;
        key.alpha[n] = bp[0xC1 + 2 * n] & 0xFFFFFF;
        const StageReads reads = stage_reads(key.color[n], key.alpha[n]);
        Order o = stage_order(orders, n);
        Indirect i = stage_indirect(bp[0x10 + n]);
        const bool lookup_there = i.lookup < lookups;
        if (!lookup_there && (i.matrix || i.bump)) note(Note::LookupMissing, bp[0x10 + n]);
        if (i.kind == 3 && i.matrix) note(Note::IndirectKind, bp[0x10 + n]);

        const bool sampled = o.enable && coordinates && (reads.texel || (key.z_texture && int(n) == z_source));
        const bool needed = sampled || next_adds;
        if (!sampled) o.map = o.enable = 0;
        o.coordinate = needed ? coordinate(o.coordinate) : 0;
        if (reads.texel && coordinates) used_coordinates = std::max(used_coordinates, 1u);  // a stage without a texture reads 255 when there are coordinates, otherwise 0

        if (!reads.raster) o.channel = 0;
        else if (o.channel > 1 && ((o.channel != kBump && o.channel != kBumpWide) || !lookup_there || !i.bump)) o.channel = kNothing;
        if (o.channel != kBump && o.channel != kBumpWide) i.bump = 0;
        if (!needed || !lookup_there || i.kind == 3) i.matrix = 0;
        if (!i.matrix) i.kind = i.bias = 0;
        if (i.kind) i.bias &= i.kind;                                               // only s, or only t, is read
        if (!i.matrix && !i.bump) i.lookup = i.format = 0;
        if (!needed) i.wrap_s = i.wrap_t = i.add_previous = 0;
        if (i.wrap_s == 7) i.wrap_s = 6;
        if (i.wrap_t == 7) i.wrap_t = 6;
        if (!n) i.add_previous = 0;                                                 // there is none
        if (!sampled || !(i.matrix || i.wrap_s || i.wrap_t || i.add_previous)) i.plain_lod = 0;
        next_adds = i.add_previous;
        order[n] = o;
        indirect[n] = i;

        if (i.matrix || i.bump) used_lookups |= 1u << i.lookup;
        if (!reads.raster) key.alpha[n] &= ~3u;
        if (!reads.texel) key.alpha[n] &= ~12u;
        for (const uint32_t table : {reads.raster ? bits(key.alpha[n], 0, 2) : 4u, reads.texel ? bits(key.alpha[n], 2, 2) : 4u})
            if (table < 4) key.konst[2 * table] |= konst[2 * table] & 15, key.konst[2 * table + 1] |= konst[2 * table + 1] & 15;
        uint32_t color = reads.color_konst ? color_konst(konst, n) : 0, alpha = reads.alpha_konst ? alpha_konst(konst, n) : 0;
        if (color >= 8 && color < 12) color = 8;                                    // no such constant: 0
        if (alpha >= 8 && alpha < 16) alpha = 8;
        key.konst[n / 2] |= (color | alpha << 5) << konst_shift(n);
    }
    for (uint32_t n = 0; n < stages; ++n) {
        key.order[n / 2] |= packed(order[n], n);
        key.indirect[n] = packed(indirect[n]);
    }
    uint32_t lookup_count = 0;
    for (uint32_t l = 0; l < 4; ++l) {
        if (!(used_lookups >> l & 1)) continue;
        lookup_count = l + 1;
        key.indirect_order |= (lookup_map(bp[0x27], l) | coordinate(lookup_coordinate(bp[0x27], l)) << 3) << 6 * l;
        key.indirect_scale[l / 2] |= bp[0x25 + l / 2] & 0xFFu << 8 * (l & 1);
    }
    key.general = used_coordinates | (stages - 1) << 10 | lookup_count << 16;
    return key;
}

}  // namespace nue::legacy::dol::gx
