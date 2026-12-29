// Batches: the four ways in which a game gives vertices, what is joined, what is mixed; and the vertex given by hand in every form that the chip has.
#include "chip_guest.hpp"
#include "nue_test.h"

using namespace nue::legacy::xbox;
using namespace nue::legacy::xbox::gfx;
using namespace xbox_test;

static std::vector<uint32_t> words;
static void say(uint32_t method, std::initializer_list<uint32_t> values) { words.push_back(methods(0, method, uint32_t(values.size()))); words.insert(words.end(), values); }
static void run(ChipGuest& g) { g.chip.run(words); words.clear(); }
static uint32_t shorts(int low, int high) { return uint32_t(low & 0xFFFF) | uint32_t(high) << 16; }

TEST_CASE(arrays) {
    ChipGuest g(false);
    say(kVertexArrayOffset, {0x1000});
    say(kBeginEnd, {6});
    words.push_back(same_method(0, kDrawArrays, 3));                // 256 + 256 + 16 vertices, one after the other
    for (uint32_t range : {0xFF000000u, 0xFF000100u, 0x0F000200u}) words.push_back(range);
    say(kDrawArrays, {0x02001000});                                 // and three from somewhere else
    say(kBeginEnd, {0});
    run(g);
    CHECK_EQ(g.renderer.count(Asked::Draw), 1u);
    const Batch& b = g.renderer.last(Asked::Draw)->batch;
    CHECK(b.primitive == Primitive::TriangleStrip);
    CHECK_EQ(b.ranges.size(), size_t(2));
    if (b.ranges.size() != 2) return;
    CHECK(b.ranges[0].first == 0 && b.ranges[0].count == 528);
    CHECK(b.ranges[1].first == 0x1000 && b.ranges[1].count == 3);
    CHECK(b.indices.empty() && b.inline_words.empty() && b.vertices.empty());
    CHECK_EQ(g.renderer.last(Asked::Draw)->state->get(kVertexArrayOffset), 0x1000u);
}

TEST_CASE(elements) {
    ChipGuest g(false);
    say(kBeginEnd, {5});
    words.push_back(same_method(0, kElements16, 2)); words.push_back(0x00020001); words.push_back(0x00040003);
    say(kElement32, {5});                                           // the odd one at the end comes with 32 bits
    say(kElement32, {0x00012345});
    say(kBeginEnd, {0});
    run(g);
    const std::vector<uint32_t> expected = {1, 2, 3, 4, 5, 0x12345};
    CHECK_EQ(g.renderer.count(Asked::Draw), 1u);
    CHECK(g.renderer.last(Asked::Draw)->batch.indices == expected);
    CHECK(g.renderer.last(Asked::Draw)->batch.ranges.empty());
    // ranges and indices in one batch: all of it by number, in order
    say(kBeginEnd, {1});
    say(kDrawArrays, {0x01000010});
    say(kElements16, {0x00070006});
    say(kDrawArrays, {0x01000020});
    say(kBeginEnd, {0});
    run(g);
    const std::vector<uint32_t> mixed = {0x10, 0x11, 6, 7, 0x20, 0x21};
    CHECK_EQ(g.renderer.count(Asked::Draw), 2u);
    CHECK(g.renderer.last(Asked::Draw)->batch.indices == mixed);
    CHECK(g.renderer.last(Asked::Draw)->batch.ranges.empty());
    CHECK(g.machine.logged.empty());
}

TEST_CASE(inline_words) {
    ChipGuest g(false);
    say(kVertexArrayFormat, {0x00001032});                          // three floats, 16 bytes apart
    say(kBeginEnd, {8});
    words.push_back(same_method(0, kInlineArray, 8));
    for (uint32_t n = 0; n < 8; ++n) words.push_back(0x100 + n);
    words.push_back(same_method(0, kInlineArray, 8));
    for (uint32_t n = 8; n < 16; ++n) words.push_back(0x100 + n);
    say(kBeginEnd, {0});
    run(g);
    CHECK_EQ(g.renderer.count(Asked::Draw), 1u);
    const Batch& b = g.renderer.last(Asked::Draw)->batch;
    CHECK(b.primitive == Primitive::Quads);
    CHECK_EQ(b.inline_words.size(), size_t(16));
    for (uint32_t n = 0; n < b.inline_words.size(); ++n) CHECK_EQ(b.inline_words[n], 0x100 + n);
}

TEST_CASE(by_hand) {
    ChipGuest g(false);
    say(kDiffuse4ub, {0xFF804020});                                 // outside a batch: the value of the vertices that come
    say(kBeginEnd, {5});
    say(kVertex3f, {bits(1), bits(2), bits(3)});
    say(kTexCoord0_2f, {bits(0.5f), bits(0.25f)});
    say(kVertex4f, {bits(4), bits(5), bits(6), bits(7)});
    say(kDiffuse3f, {bits(1), bits(0), bits(0.5f)});
    say(kAttribute4f, {bits(8), bits(9), bits(10), bits(11)});      // attribute 0 by its number completes the vertex as well
    say(kBeginEnd, {0});
    run(g);
    CHECK_EQ(g.renderer.count(Asked::Draw), 1u);
    const auto& v = g.renderer.last(Asked::Draw)->batch.vertices;
    CHECK_EQ(v.size(), size_t(3));
    if (v.size() != 3) return;
    const auto is = [&](unsigned vertex, unsigned slot, float x, float y, float z, float w) {
        const auto& a = v[vertex][slot];
        const bool same = a[0] == x && a[1] == y && a[2] == z && a[3] == w;
        if (!same) std::printf("  vertex %u attribute %u: %g %g %g %g\n", vertex, slot, a[0], a[1], a[2], a[3]);
        return same;
    };
    CHECK(is(0, 0, 1, 2, 3, 1));
    CHECK(is(0, 3, 32 / 255.0f, 64 / 255.0f, 128 / 255.0f, 1));     // red in the low byte
    CHECK(is(0, 9, 0, 0, 0, 0));                                    // what came behind the position belongs to the next one
    CHECK(is(1, 0, 4, 5, 6, 7));
    CHECK(is(1, 9, 0.5f, 0.25f, 0, 1));
    CHECK(is(2, 0, 8, 9, 10, 11));
    CHECK(is(2, 3, 1, 0, 0.5f, 1));
}

TEST_CASE(every_form) {
    ChipGuest g(false);
    const auto after = [&](unsigned slot) {
        say(kClear, {0});
        run(g);
        return g.renderer.last(Asked::Clear)->state->attribute[slot];
    };
    using V = std::array<float, 4>;
    say(kNormal3f, {bits(1), bits(2), bits(3)}); CHECK((after(2) == V{1, 2, 3, 1}));
    say(kNormal3s, {shorts(32767, -32767), shorts(-32768, 99)}); CHECK((after(2) == V{1, -1, -1, 1}));
    say(kDiffuse4f, {bits(1), bits(2), bits(3), bits(4)}); CHECK((after(3) == V{1, 2, 3, 4}));
    say(kSpecular3f, {bits(1), bits(2), bits(3)}); CHECK((after(4) == V{1, 2, 3, 1}));
    say(kSpecular4f, {bits(1), bits(2), bits(3), bits(4)}); CHECK((after(4) == V{1, 2, 3, 4}));
    say(kSpecular4ub, {0x000000FF}); CHECK((after(4) == V{1, 0, 0, 0}));
    const uint32_t stage[4][4] = {{kTexCoord0_2f, kTexCoord0_2s, kTexCoord0_4f, kTexCoord0_4s}, {kTexCoord1_2f, kTexCoord1_2s, kTexCoord1_4f, kTexCoord1_4s},
                                  {kTexCoord2_2f, kTexCoord2_2s, kTexCoord2_4f, kTexCoord2_4s}, {kTexCoord3_2f, kTexCoord3_2s, kTexCoord3_4f, kTexCoord3_4s}};
    for (unsigned n = 0; n < 4; ++n) {
        say(stage[n][2], {bits(1), bits(2), bits(3), bits(4)}); CHECK((after(9 + n) == V{1, 2, 3, 4}));
        say(stage[n][0], {bits(5), bits(6)}); CHECK((after(9 + n) == V{5, 6, 0, 1}));
        say(stage[n][3], {shorts(1, -2), shorts(300, 4)}); CHECK((after(9 + n) == V{1, -2, 300, 4}));       // shorts are numbers, not fractions
        say(stage[n][1], {shorts(-7, 8)}); CHECK((after(9 + n) == V{-7, 8, 0, 1}));
    }
    say(kFogCoord, {bits(0.75f)}); CHECK((after(5) == V{0.75f, 0.75f, 0.75f, 0.75f}));
    say(kWeight4f, {bits(1), bits(2), bits(3), bits(4)}); CHECK((after(1) == V{1, 2, 3, 4}));
    say(kWeight3f, {bits(1), bits(2), bits(3)}); CHECK((after(1) == V{1, 2, 3, 1}));
    say(kWeight2f, {bits(1), bits(2)}); CHECK((after(1) == V{1, 2, 0, 1}));
    say(kWeight1f, {bits(9)}); CHECK((after(1) == V{9, 0, 0, 1}));
    for (const unsigned slot : {1u, 6u, 15u}) {
        say(kAttribute4f + 16 * slot, {bits(1), bits(2), bits(3), bits(4)}); CHECK((after(slot) == V{1, 2, 3, 4}));
        say(kAttribute2f + 8 * slot, {bits(5), bits(6)}); CHECK((after(slot) == V{5, 6, 0, 1}));
        say(kAttribute2s + 4 * slot, {shorts(3, -3)}); CHECK((after(slot) == V{3, -3, 0, 1}));
        say(kAttribute4s + 8 * slot, {shorts(1, 2), shorts(3, -4)}); CHECK((after(slot) == V{1, 2, 3, -4}));
        say(kAttribute4ub + 4 * slot, {0xFF00FF00}); CHECK((after(slot) == V{0, 1, 0, 1}));
    }
    CHECK_EQ(g.renderer.count(Asked::Draw), 0u);
    CHECK(g.machine.logged.empty());
}

TEST_CASE(odd_batches) {
    ChipGuest g(false);
    // an end without a beginning, a batch with nothing in it, vertices outside: nothing is drawn
    say(kBeginEnd, {0}); say(kBeginEnd, {5}); say(kBeginEnd, {0});
    say(kVertex3f, {0, 0, 0});
    run(g);
    CHECK_EQ(g.renderer.count(Asked::Draw), 0u);
    CHECK(g.machine.logged.empty());
    say(kDrawArrays, {0x02000000});
    run(g);
    CHECK_EQ(g.renderer.count(Asked::Draw), 0u);
    CHECK_EQ(g.machine.logged.size(), size_t(1));
    // two kinds in one batch: both are drawn
    say(kBeginEnd, {1}); say(kDrawArrays, {0x02000000}); say(kVertex3f, {0, 0, 0}); say(kBeginEnd, {0});
    run(g);
    CHECK_EQ(g.renderer.count(Asked::Draw), 2u);
    // a primitive that is none
    say(kBeginEnd, {11}); say(kDrawArrays, {0x02000000}); say(kBeginEnd, {0});
    run(g);
    CHECK_EQ(g.renderer.count(Asked::Draw), 2u);
}

TEST_MAIN_BEGIN
    RUN(arrays);
    RUN(elements);
    RUN(inline_words);
    RUN(by_hand);
    RUN(every_form);
    RUN(odd_batches);
TEST_MAIN_END
