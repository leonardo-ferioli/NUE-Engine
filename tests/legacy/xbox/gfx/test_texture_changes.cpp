// The rule for changes of README.md: nothing is uploaded when nothing changed, and what a program writes is seen when the rule says so.
#include "test_texture_scene.hpp"

#include <algorithm>

using namespace xbox_test;

namespace {
// 512 x 512 of A8R8G8B8 in rows without gaps, so that a word's place in memory is its place in the picture: 1 MiB, 256 pages.
constexpr StageWords kLarge{.address = 0x100000, .number = 0x12, .width = 512, .height = 512, .pitch = 2048};
constexpr uint32_t kLargeBytes = 512 * 512 * 4;

struct Large : TextureScene {
    d3d::ViewId view;
    // Until nothing makes the cache careful any more
    explicit Large(uint32_t quiet = 20) : TextureScene(4u << 20) {
        fill(kLarge.address, kLargeBytes / 4, 1);
        for (uint32_t n = 0; n < quiet; ++n) { view = bind(kLarge); cache->end_frame(); }
        CHECK_EQ(gpu.uploads(), 1u);
    }
    uint32_t shown(uint32_t word) const { return gpu.pixel(view, word % 512, word / 512); }
    uint32_t there(uint32_t word) const { return ram.read32(kLarge.address + 4 * word); }
    bool all_shown() const {
        for (uint32_t n = 0; n < kLargeBytes / 4; ++n) if (shown(n) != there(n)) return false;
        return true;
    }
};
}  // namespace

TEST_CASE(numbers) {
    std::vector<uint8_t> page(4096);
    for (uint32_t n = 0; n < 4096; ++n) page[n] = uint8_t(n * 31 + n / 256);
    const uint64_t all = tex::hash_bytes(page.data(), page.size());
    CHECK(tex::hash_bytes(page.data(), 4095) != all && tex::hash_bytes(page.data(), 0) != 0);
    std::array<uint64_t, tex::kPageParts> parts;
    for (uint32_t p = 0; p < tex::kPageParts; ++p) parts[p] = tex::hash_part(page.data(), p, 0, 4096);
    // Each byte belongs to one part, and changes the number of that one only.
    unsigned wrong = 0, inside = 0;
    for (uint32_t at = 0; at < 4096; at += 13) {
        page[at] ^= uint8_t(1u << (at & 7));
        wrong += tex::hash_bytes(page.data(), page.size()) == all;
        unsigned different = 0;
        for (uint32_t p = 0; p < tex::kPageParts; ++p) different += tex::hash_part(page.data(), p, 0, 4096) != parts[p];
        wrong += different != 1;
        // Of a page that the texture has only from 100 to 3000, the rest does not count
        const uint32_t part = at / 64 % tex::kPageParts;
        page[at] ^= uint8_t(1u << (at & 7));
        const uint64_t some = tex::hash_part(page.data(), part, 100, 3000);
        page[at] ^= uint8_t(1u << (at & 7));
        const bool counts = tex::hash_part(page.data(), part, 100, 3000) != some;
        wrong += counts != (at >= 100 && at < 3000);
        inside += counts;
        page[at] ^= uint8_t(1u << (at & 7));
    }
    CHECK_EQ(wrong, 0u);
    CHECK(inside > 200);
}

TEST_CASE(nothing_changed) {
    TextureScene t;
    t.fill(0x1000, 4096, 7);
    const StageWords flat{.address = 0x1000, .log_width = 6, .log_height = 6, .levels = 7}, cube{.address = 0x1000, .number = 0x0C, .log_width = 4, .log_height = 4, .levels = 5, .cube = true};
    for (uint32_t frame = 0; frame < 40; ++frame) {
        for (uint32_t draw = 0; draw < 5; ++draw) { t.bind(flat); t.bind(cube, 1); }
        t.cache->end_frame();
    }
    CHECK(t.gpu.created == 2 && t.gpu.updated == 0);
    CHECK_EQ(t.cache->statistics().updated, 0u);
}
// Up to 64 KiB every byte is compared once per frame.
TEST_CASE(any_byte_of_a_small_one) {
    TextureScene t;
    t.fill(0x1000, 16384, 3);
    const StageWords words{.address = 0x1000, .log_width = 7, .log_height = 7};                         // 64 KiB
    d3d::ViewId view = t.bind(words);
    unsigned missed = 0;
    for (uint32_t at = 0, n = 0; at < 65536; at += 773, ++n) {
        for (uint32_t frame = 0; frame < (n % 5 == 0 ? 12u : 1u); ++frame) { t.cache->end_frame(); t.bind(words); }        // sometimes after a long rest
        const unsigned before = t.gpu.updated;
        t.cache->end_frame();
        *t.ram.at(0x1000 + at) ^= 0x10;
        CHECK(t.bind(words) == view);
        missed += t.gpu.updated != before + 1;
        uint32_t x = 0, y = 0;
        for (uint32_t bit = 0; bit < 7; ++bit) { x |= (at / 4 >> (2 * bit) & 1) << bit; y |= (at / 4 >> (2 * bit + 1) & 1) << bit; }
        missed += t.gpu.pixel(view, x, y) != t.ram.read32(0x1000 + at / 4 * 4);
    }
    CHECK_EQ(missed, 0u);
}
// Only what lies in the page that changed is given again.
TEST_CASE(levels_of_the_page) {
    TextureScene t;
    t.fill(0x1000, 8192, 3);
    const StageWords words{.address = 0x1000, .log_width = 6, .log_height = 6, .levels = 7};           // 16 KiB, 4 KiB, 1 KiB...: the pages 0 to 3, page 4, page 5
    const d3d::ViewId view = t.bind(words);
    const auto change = [&](uint32_t at) {
        const unsigned before = t.gpu.updated;
        t.cache->end_frame();
        *t.ram.at(at) ^= 0xFF;
        t.bind(words);
        return t.gpu.updated - before;
    };
    CHECK_EQ(change(0x1000 + 9000), 1u);
    CHECK_EQ(change(0x5000 + 100), 1u);
    CHECK_EQ(change(0x6000 + 4), 5u);                               // the five smallest share one
    CHECK_EQ(t.gpu.pixel(view, 1, 0, 0, 2), t.ram.read32(0x6004));

    t.fill(0x20000, 8192, 3);
    const StageWords cube{.address = 0x20000, .log_width = 5, .log_height = 5, .cube = true};           // a page for each face
    const d3d::ViewId faces = t.bind(cube);
    const unsigned before = t.gpu.updated;
    t.cache->end_frame();
    t.ram.write32(0x23000, 0xFF00FF00);
    t.bind(cube);
    CHECK_EQ(t.gpu.updated, before + 1);
    CHECK_EQ(t.gpu.pixel(faces, 0, 0, 0, 0, 3), 0xFF00FF00u);
}
TEST_CASE(neighbours_in_the_same_page) {
    TextureScene t;
    const StageWords words{.address = 0x1080};                      // 256 bytes in the middle of a page
    t.bind(words);
    for (const uint32_t at : {0x1000u, 0x107Cu, 0x1180u, 0x1FFCu}) { t.cache->end_frame(); t.ram.write32(at, 0xFFFFFFFF); t.bind(words); }
    CHECK_EQ(t.gpu.uploads(), 1u);
    for (const uint32_t at : {0x1080u, 0x117Cu}) { t.cache->end_frame(); t.ram.write32(at, 0xFFFFFFFF); t.bind(words); }
    CHECK_EQ(t.gpu.uploads(), 3u);
}
TEST_CASE(there_and_back) {
    TextureScene t;
    const StageWords words{.address = 0x1000};
    const d3d::ViewId view = t.bind(words);
    for (uint32_t n = 0; n < 6; ++n) {
        t.cache->end_frame();
        t.ram.write32(0x1000, n % 2 ? 0 : 0xFFFFFFFF);
        t.bind(words);
        CHECK_EQ(t.gpu.pixel(view, 0), n % 2 ? 0u : 0xFFFFFFFFu);
    }
}

// A large one that rests: a sixteenth of it per frame, and that sixteenth has something of every KiB.
TEST_CASE(a_large_one_that_rests) {
    Large t;
    const uint64_t before = t.cache->statistics().compared;
    for (uint32_t n = 0; n < 32; ++n) { t.bind(kLarge); t.bind(kLarge); t.cache->end_frame(); }
    CHECK_EQ(t.cache->statistics().compared - before, uint64_t(2 * kLargeBytes));                       // 32 frames: each byte twice
    CHECK_EQ(t.gpu.uploads(), 1u);
}
TEST_CASE(a_piece_of_a_large_one) {
    for (const uint32_t at : {0u, 5u * 4096, 100u * 4096 + 1728, 255u * 4096 + 3072}) {
        Large t(20 + at / 4096 % 16);
        t.fill(kLarge.address + at, 256, 99);                       // 1 KiB, seen at once
        t.bind(kLarge);
        CHECK_EQ(t.gpu.updated, 1u);
        CHECK(t.all_shown());
    }
}
TEST_CASE(a_word_of_a_large_one) {
    for (const uint32_t word : {0u, 1000u, 70000u, 262143u}) {
        Large t;
        t.ram.write32(kLarge.address + 4 * word, 0xFFABCDEF);
        uint32_t frames = 0;
        while (t.gpu.updated == 0 && frames < 100) { t.bind(kLarge); t.cache->end_frame(); ++frames; }
        CHECK(frames >= 1 && frames <= 16 && t.shown(word) == 0xFFABCDEF);
        // For a while after it any word is seen at once
        t.ram.write32(kLarge.address + 4 * (word ^ 777), 0xFF012345);
        t.bind(kLarge);
        CHECK(t.gpu.updated == 2 && t.all_shown());
    }
}
// Part of it is found, and the rest changed too: never half a picture.
TEST_CASE(all_of_a_change_at_once) {
    Large t;
    for (uint32_t n = 0; n < kLargeBytes / 4; n += 100) t.ram.write32(kLarge.address + 4 * n, 0xFF000000 | n);
    t.bind(kLarge);
    CHECK(t.gpu.updated == 1 && t.all_shown());
}
TEST_CASE(a_large_one_that_moves) {                                 // the picture of a film, and a map that changes by a word
    Large t(1);
    for (uint32_t frame = 0; frame < 30; ++frame) {
        t.ram.write32(kLarge.address + 4 * (frame * 8191 % 262144), 0xFF000000 | frame);
        t.bind(kLarge);
        CHECK_EQ(t.gpu.updated, frame + 1);
        t.cache->end_frame();
    }
    CHECK(t.all_shown());
}
TEST_CASE(twice_in_a_frame) {
    TextureScene t;
    const StageWords words{.address = 0x1000};
    const d3d::ViewId view = t.bind(words);
    for (uint32_t frame = 0; frame < 5; ++frame) {
        t.cache->end_frame();
        for (uint32_t draw = 0; draw < 4; ++draw) {                 // letters that are written over each other between draws
            t.ram.write32(0x1000, 0xFF000000 | frame << 8 | draw);
            t.bind(words);
            CHECK_EQ(t.gpu.pixel(view, 0), 0xFF000000 | frame << 8 | draw);
        }
    }
    CHECK_EQ(t.gpu.updated, 20u);

    Large large(1);
    large.fill(kLarge.address, 64, 1000);
    large.bind(kLarge);
    large.fill(kLarge.address + 0x8000, 256, 2000);
    large.bind(kLarge);
    CHECK(large.gpu.updated == 2 && large.all_shown());
}
// What the rule cannot see in the same frame comes with the next one.
TEST_CASE(a_first_change_after_a_bind) {
    TextureScene t;
    const StageWords words{.address = 0x1000};
    const d3d::ViewId view = t.bind(words);
    t.ram.write32(0x1000, 0xFF123456);
    t.bind(words);
    CHECK_EQ(t.gpu.updated, 0u);
    t.cache->end_frame();
    t.bind(words);
    CHECK_EQ(t.gpu.pixel(view, 0), 0xFF123456u);
}
TEST_CASE(after_a_pause) {
    Large t;
    for (uint32_t n = 0; n < 5; ++n) t.cache->end_frame();          // nobody binds it: a level is loaded over it, word by word
    t.ram.write32(kLarge.address + 4 * 12345, 0xFFABCDEF);
    t.bind(kLarge);
    CHECK(t.gpu.updated == 1 && t.shown(12345) == 0xFFABCDEF);
}

// The chip says where it writes: those pages are compared in full, also in the same frame.
TEST_CASE(writes_of_the_chip) {
    Large t;
    t.bind(kLarge);
    for (const uint32_t word : {5u, 131072u, 262143u}) {
        const unsigned before = t.gpu.updated;
        t.ram.write32(kLarge.address + 4 * word, 0xFF000000 | word);
        t.cache->changed(kLarge.address + 4 * word, 4);
        t.bind(kLarge);
        CHECK(t.gpu.updated == before + 1 && t.shown(word) == (0xFF000000 | word));
    }
    // Elsewhere, or with the same bytes as before: nothing to do
    const unsigned before = t.gpu.updated;
    for (uint32_t n = 0; n < 20; ++n) { t.cache->end_frame(); t.cache->changed(0x1000, 4096); t.cache->changed(kLarge.address, kLargeBytes); t.bind(kLarge); }
    CHECK_EQ(t.gpu.updated, before);
    t.cache->changed(0x3FFFFF0, 0x7FFFFFFF);                        // out of all memory: no harm
    t.cache->changed(0, 0);
    t.bind(kLarge);
    CHECK_EQ(t.gpu.updated, before);
}
TEST_CASE(the_same_target_again) {                                  // drawn, read, drawn, read: the second time counts too
    Large t;
    t.bind(kLarge);
    for (uint32_t n = 0; n < 3; ++n) {
        t.ram.write32(kLarge.address + 0x4004, 0xFF000000 | n);
        for (uint32_t draw = 0; draw < 3; ++draw) t.cache->changed(kLarge.address + 0x4000, 64);
        t.bind(kLarge);
        CHECK_EQ(t.shown(0x1001), 0xFF000000 | n);
    }
}

// The pages of a program lie anywhere, and one may get another place.
TEST_CASE(a_page_in_another_place) {
    TextureScene t;
    t.fill(0x4F00, 1024, 1);
    t.scatter();
    const StageWords words{.address = 0x4F00, .number = 0x12, .width = 32, .height = 32, .pitch = 128};         // 4 KiB in two pages
    const d3d::ViewId view = t.bind(words);
    t.cache->end_frame();
    t.ram.write32(0x5004, 0xFF00FF00);
    t.bind(words);
    CHECK(t.gpu.updated == 1 && t.gpu.pixel(view, 1, 2) == 0xFF00FF00);
    t.cache->end_frame();
    std::vector<uint8_t> place(kPage);
    std::memcpy(place.data(), t.ram.at(0x5000, kPage), kPage);
    t.ram.set_page(5, place.data());
    t.bind(words);
    CHECK_EQ(t.gpu.updated, 1u);                                    // the same bytes in another place
    t.cache->end_frame();
    t.ram.write32(0x5008, 0xFF0000FF);
    CHECK(place[8] == 0xFF);
    t.bind(words);
    CHECK(t.gpu.updated == 2 && t.gpu.pixel(view, 2, 2) == 0xFF0000FF);
}

TEST_MAIN_BEGIN
    RUN(numbers);
    RUN(nothing_changed);
    RUN(any_byte_of_a_small_one);
    RUN(levels_of_the_page);
    RUN(neighbours_in_the_same_page);
    RUN(there_and_back);
    RUN(a_large_one_that_rests);
    RUN(a_piece_of_a_large_one);
    RUN(a_word_of_a_large_one);
    RUN(all_of_a_change_at_once);
    RUN(a_large_one_that_moves);
    RUN(twice_in_a_frame);
    RUN(a_first_change_after_a_bind);
    RUN(after_a_pause);
    RUN(writes_of_the_chip);
    RUN(the_same_target_again);
    RUN(a_page_in_another_place);
TEST_MAIN_END
