// Where levels, faces, slices and borders lie, and that the renderer's levels get the right texels of them.
#include "test_texture_scene.hpp"

#include "texture/blocks.hpp"
#include "texture/swizzle.hpp"

using namespace xbox_test;
using gfx::tex::Problem;

namespace {
tex::TextureLayout layout_of(const StageWords& words, Problem expected = Problem::None) {
    gfx::KelvinState s;
    words.put(s, 1);
    tex::TextureLayout t;
    const Problem problem = tex::texture_layout(s, 1, t);
    CHECK(problem == expected);
    return t;
}
}  // namespace

TEST_CASE(levels) {
    const tex::TextureLayout t = layout_of({.log_width = 3, .log_height = 2, .levels = 9});
    CHECK_EQ(t.levels, 4u);                                         // 8 x 4, 4 x 2, 2 x 1, 1 x 1, whatever the word asks for
    const uint32_t at[4] = {0, 128, 160, 168};
    for (uint32_t n = 0; n < 4; ++n) CHECK_EQ(t.level[n].at, at[n]);
    CHECK_EQ(t.bytes, 172u);
    CHECK(t.level[2].width == 2 && t.level[2].height == 1);

    CHECK_EQ(layout_of({.levels = 0}).levels, 1u);
    CHECK_EQ(layout_of({.levels = 4, .most = 0x000}).levels, 1u);  // the clamp keeps the sampler from the others
    CHECK_EQ(layout_of({.levels = 4, .most = 0x100}).levels, 2u);
    CHECK_EQ(layout_of({.levels = 4, .most = 0x101}).levels, 3u);  // between the levels 1 and 2
    CHECK_EQ(layout_of({.levels = 3, .most = 0xFFF}).levels, 3u);
}
TEST_CASE(compressed_levels) {
    const tex::TextureLayout t = layout_of({.number = 0x0C, .log_width = 4, .log_height = 4, .levels = 5});
    const uint32_t bytes[5] = {128, 32, 8, 8, 8};                   // from 4 texels down one block each
    for (uint32_t n = 0; n < 5; ++n) CHECK_EQ(t.level[n].bytes, bytes[n]);
    CHECK_EQ(layout_of({.number = 0x0F, .log_width = 4, .log_height = 4}).bytes, 256u);
}
TEST_CASE(faces) {
    const tex::TextureLayout small = layout_of({.number = 0x05, .log_width = 2, .log_height = 2, .cube = true});
    CHECK(small.shape == gfx::frag::Shape::Cube && small.faces == 6);
    CHECK_EQ(small.level[0].bytes, 32u);
    CHECK_EQ(small.at(1, 0), 128u);
    CHECK_EQ(small.bytes, 5 * 128 + 32u);                           // behind the last face nothing has to be there
    const tex::TextureLayout levels = layout_of({.number = 0x0C, .log_width = 4, .log_height = 4, .levels = 5, .cube = true});
    CHECK_EQ(levels.at(2, 1), 2 * 256 + 128u);                      // 184 bytes a face, and the next one at 256
    layout_of({.log_width = 4, .log_height = 3, .cube = true}, Problem::CubeNotSquare);
}
TEST_CASE(volumes) {
    const tex::TextureLayout t = layout_of({.log_width = 3, .log_height = 3, .log_depth = 2, .levels = 4, .dimensions = 3});
    const uint32_t at[4] = {0, 1024, 1024 + 128, 1024 + 128 + 16};
    for (uint32_t n = 0; n < 4; ++n) CHECK_EQ(t.level[n].at, at[n]);
    CHECK(t.level[1].depth == 2 && t.level[2].depth == 1 && t.level[3].depth == 1);
    CHECK_EQ(layout_of({.log_depth = 2}).level[0].depth, 1u);       // a flat texture has none, whatever the word says
    CHECK_EQ(layout_of({.dimensions = 1}).level[0].height, 1u);
}
TEST_CASE(borders) {
    const tex::TextureLayout t = layout_of({.log_width = 4, .log_height = 2, .levels = 3, .border = true});
    CHECK(t.level[0].width == 32 && t.level[0].height == 16);
    CHECK(t.level[1].width == 16 && t.level[1].height == 16 && t.level[2].width == 16);        // none is narrower than its border and eight texels
    CHECK_EQ(t.level[1].at, 32u * 16 * 4);
    const tex::TextureLayout box = layout_of({.log_width = 0, .log_height = 4, .log_depth = 2, .dimensions = 3, .border = true});
    CHECK(box.level[0].width == 16 && box.level[0].height == 32 && box.level[0].depth == 16);
}
TEST_CASE(rows) {
    const tex::TextureLayout t = layout_of({.number = 0x11, .width = 100, .height = 10, .pitch = 256});
    CHECK(t.level[0].width == 100 && t.level[0].height == 10 && t.pitch == 256 && t.levels == 1);
    CHECK_EQ(t.bytes, 9 * 256 + 200u);                              // not a byte behind the last texel
    CHECK_EQ(layout_of({.number = 0x24, .width = 5, .height = 1, .pitch = 64}).bytes, 12u);    // a pair is whole
    CHECK_EQ(layout_of({.number = 0x12, .levels = 5, .width = 4, .height = 4, .pitch = 64}).levels, 1u);
    layout_of({.number = 0x12, .dimensions = 3, .width = 4, .height = 4, .pitch = 64}, Problem::RowsNotFlat);
    layout_of({.number = 0x12, .cube = true, .width = 4, .height = 4, .pitch = 64}, Problem::RowsNotFlat);
}
TEST_CASE(what_is_none) {
    layout_of({.number = 0x08}, Problem::UnknownFormat);
    layout_of({.number = 0xF3}, Problem::UnknownFormat);
    layout_of({.log_width = 15, .log_height = 15, .log_depth = 15, .levels = 15, .dimensions = 3, .border = true}, Problem::TooLarge);
    layout_of({.number = 0x00, .log_width = 15, .log_height = 1}, Problem::TooLarge);
    layout_of({.number = 0x12, .width = 60000, .height = 60000, .pitch = 0xFFFF}, Problem::TooLarge);
}
// The shaders count with the same sizes.
TEST_CASE(the_shader_agrees) {
    for (uint32_t number = 0; number < tex::kColorFormats; ++number) for (const bool border : {false, true}) for (uint32_t dimensions = 1; dimensions <= 3; ++dimensions) {
        const tex::Layout order = tex::color_format(number).layout;
        if (order == tex::Layout::Unknown || number == 0x3D || number == 0x3E || (order == tex::Layout::Linear && dimensions == 3)) continue;
        StageWords words{.number = number, .log_width = 5, .log_height = 3, .log_depth = 2, .dimensions = dimensions, .border = border, .width = 77, .height = 33, .pitch = 512};
        if (dimensions < 3) words.log_depth = 0;
        if (dimensions < 2) words.log_height = 0;
        gfx::KelvinState s;
        words.put(s, 0);
        tex::TextureLayout t;
        CHECK(tex::texture_layout(s, 0, t) == Problem::None);
        const std::array<uint32_t, 3> size = gfx::frag::stored_size(s, 0);
        CHECK(size[0] == t.level[0].width && size[1] == t.level[0].height && size[2] == t.level[0].depth);
        CHECK_EQ(gfx::frag::has_border(s, 0), t.border);
    }
}
TEST_CASE(addresses) {
    gfx::KelvinState s;
    s.texture_a = {0x1000, 0xFFFFF};
    s.texture_b = {0x8000, 0xFFFFF};
    StageWords{.address = 0x240, .palette = 0x3000 | 2u << 2}.put(s, 2);
    CHECK_EQ(tex::texture_address(s, 2), 0x1240u);
    CHECK(tex::palette_of(s, 2).address == 0x4000 && tex::palette_of(s, 2).colors == 64);
    StageWords{.address = 0x240, .second_object = true, .palette = 0x30C0 | 1}.put(s, 2);
    CHECK_EQ(tex::texture_address(s, 2), 0x8240u);
    CHECK(tex::palette_of(s, 2).address == 0xB0C0 && tex::palette_of(s, 2).colors == 256);
}

// With a border the picture of a smaller level is not where the shader looks for it, at the same part of the size as in level 0: it is moved there.
TEST_CASE(borders_of_smaller_levels) {
    const tex::TextureLayout t = layout_of({.log_width = 4, .log_height = 4, .levels = 5, .border = true});
    const tex::Recipe recipe = tex::recipe_of(t, 0, true);
    CHECK_EQ(tex::resource_of(t, recipe).width, 32u);
    tex::Painter painter;
    tex::Pixels out;
    const uint32_t picture[5] = {4, 2, 1, 0, 0};                    // where the 16, 8, 4, 2 and 1 texels of the picture begin
    for (uint32_t n = 0; n < 5; ++n) {
        const tex::Level& l = t.level[n];
        std::vector<uint32_t> memory(size_t(l.width) * l.height);
        const gfx::SwizzleMasks m = gfx::swizzle_masks(l.width, l.height);
        for (uint32_t y = 0; y < l.height; ++y) for (uint32_t x = 0; x < l.width; ++x) memory[gfx::swizzled_index(m, x, y)] = 0xFF000000 | y << 8 | x;
        painter.paint(t, recipe, n, reinterpret_cast<const uint8_t*>(memory.data()), out);
        const uint32_t side = 32u >> n, inside = 16u >> n;
        CHECK_EQ(out.bytes.size(), size_t(side) * side * 4);
        const auto pixel = [&](uint32_t x, uint32_t y) { uint32_t v = 0; std::memcpy(&v, &out.bytes[(size_t(y) * side + x) * 4], 4); return v; };
        CHECK(pixel(picture[n], picture[n]) == 0xFF000404);         // its first texel is the one behind four of border
        CHECK(pixel(picture[n] + inside - 1, picture[n]) == (0xFF000400 | (4 + inside - 1)));
        CHECK(pixel(0, 0) == (0xFF000000 | (4 - picture[n]) * 0x101));
    }
}
// Compressed, with a border and levels: only colours can be moved. With one level it stays compressed.
TEST_CASE(compressed_borders) {
    CHECK(tex::recipe_of(layout_of({.number = 0x0C, .log_width = 4, .log_height = 4, .levels = 1, .border = true}), 0, true).to == tex::kRenderBc1);
    const tex::TextureLayout t = layout_of({.number = 0x0C, .log_width = 4, .log_height = 4, .levels = 2, .border = true});
    const tex::Recipe recipe = tex::recipe_of(t, 0, true);
    CHECK(recipe.decode && recipe.to == tex::kRender8888);
    std::vector<uint8_t> memory(t.level[1].bytes);
    for (size_t n = 0; n < memory.size(); n += 8) { const uint32_t grey = uint32_t(n / 8) * 0x0841 % 0x7FFF; std::memcpy(&memory[n], &grey, 4); }           // each block has one colour
    tex::Painter painter;
    tex::Pixels out;
    painter.paint(t, recipe, 1, memory.data(), out);
    uint32_t expected[16], seen = 0;
    tex::decode_block(tex::Bits::Bc1, &memory[(1 * 4 + 1) * 8], expected);         // the block at (4, 4), of four in a row
    std::memcpy(&seen, &out.bytes[(2 * 16 + 2) * 4], 4);
    CHECK(seen == expected[0]);
}
TEST_CASE(what_the_renderer_gets) {
    struct Want { StageWords words; d3d::ResourceKind kind; d3d::ViewDim dim; tex::RenderFormat format; uint32_t layers; };
    const Want wants[] = {
        {{.number = 0x0E, .log_width = 5, .log_height = 3, .levels = 6}, d3d::ResourceKind::Texture2D, d3d::ViewDim::Texture2D, tex::kRenderBc2, 1},
        {{.number = 0x0F, .cube = true}, d3d::ResourceKind::Texture2D, d3d::ViewDim::Cube, tex::kRenderBc3, 6},
        {{.number = 0x0C, .log_depth = 2, .dimensions = 3}, d3d::ResourceKind::Texture3D, d3d::ViewDim::Texture3D, tex::kRenderBc1, 1},
        {{.number = 0x0C, .log_width = 1, .log_height = 5}, d3d::ResourceKind::Texture2D, d3d::ViewDim::Texture2D, tex::kRender8888, 1},     // two texels are no block for the renderer
        {{.number = 0x33}, d3d::ResourceKind::Texture2D, d3d::ViewDim::Texture2D, tex::kRender1616, 1},
        {{.number = 0x2A}, d3d::ResourceKind::Texture2D, d3d::ViewDim::Texture2D, tex::kRenderFloat, 1},
    };
    for (const Want& w : wants) {
        const tex::TextureLayout t = layout_of(w.words);
        const tex::Recipe r = tex::recipe_of(t, 0, true);
        const d3d::ResourceDesc d = tex::resource_of(t, r);
        const d3d::ViewDesc v = tex::view_of(t, r);
        CHECK(d.kind == w.kind && v.dim == w.dim && d.format == w.format && v.format == w.format && d.layers == w.layers && v.layers == w.layers);
        CHECK(d.mips == t.levels && v.mips == t.levels && ((d.misc & d3d::MiscTextureCube) != 0) == (w.layers == 6));
    }
    CHECK(tex::recipe_of(layout_of({.number = 0x0C}), 0, false).to == tex::kRender8888);
    CHECK_EQ(tex::recipe_of(layout_of({.number = 0x0C}), 15, true).row.flip, 0u);              // signs of compressed bytes are the shader's
    CHECK_EQ(tex::recipe_of(layout_of({.number = 0x07}), 9, true).row.flip, 0x80800000u);
}

TEST_MAIN_BEGIN
    RUN(levels);
    RUN(compressed_levels);
    RUN(faces);
    RUN(volumes);
    RUN(borders);
    RUN(rows);
    RUN(what_is_none);
    RUN(the_shader_agrees);
    RUN(addresses);
    RUN(borders_of_smaller_levels);
    RUN(compressed_borders);
    RUN(what_the_renderer_gets);
TEST_MAIN_END
