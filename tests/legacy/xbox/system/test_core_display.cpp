// The display: what the words of Direct3D's table mean, what the host program and the chip are told, and what a title learns of the television.
#include "test_core.hpp"
#include "av/modes.hpp"
#include "hal/smbus.hpp"

using namespace core_test;

TEST_CASE(words) {
    static constexpr struct { uint32_t word; unsigned width, height, refresh; bool interlaced, wide; } kWords[] = {
        {0x04010101, 640, 480, 60, true, false},   {0x14010101, 640, 480, 60, true, true},    {0x04020202, 720, 480, 60, true, false},   {0x20010103, 640, 480, 60, true, false},
        {0x44030307, 640, 480, 50, true, false},   {0x44040408, 720, 480, 50, true, false},   {0x44050509, 640, 576, 50, true, false},   {0x5406060A, 720, 576, 50, true, true},
        {0x0401010B, 640, 480, 60, true, false},   {0x48030314, 640, 480, 50, true, false},   {0x040F0D0F, 640, 480, 60, true, false},   {0x44100E13, 640, 480, 50, true, false},
        {0x4412101C, 640, 576, 50, true, false},   {0x88070701, 640, 480, 60, false, false},  {0x88080801, 720, 480, 60, false, false},  {0x88110F01, 640, 480, 60, false, false},
        {0x880B0A02, 1280, 720, 60, false, true},  {0x880E0C03, 1920, 1080, 60, true, true},  {0xC0060601, 640, 480, 60, false, false},  {0xC0030303, 800, 600, 60, false, false},
        {0xC0040404, 1024, 768, 60, false, false},
    };
    for (const auto& w : kWords) {
        av::Mode m;
        CHECK(av::describe(w.word, m));
        const bool same = m.width == w.width && m.height == w.height && m.refresh == w.refresh && m.interlaced == w.interlaced && m.wide == w.wide;
        if (!same) std::printf("  %08X: %ux%u at %u\n", unsigned(w.word), unsigned(m.width), unsigned(m.height), unsigned(m.refresh));
        CHECK(same);
    }
    av::Mode m;
    CHECK(av::describe(0, m) && m.width == 0);
    CHECK(!av::describe(0x04010901, m) && m.width == 0);
}

struct Screen : Device {                                    // the chip: which register got which value
    std::vector<std::pair<uint32_t, uint32_t>> written;
    uint32_t read(uint32_t, uint32_t) override { return 0; }
    void write(uint32_t offset, uint32_t, uint32_t value) override { written.push_back({offset, value}); }
};
struct Told { uint32_t width, height, pitch, format; bool operator==(const Told&) const = default; };

TEST_CASE(shown) {
    std::vector<Told> told;
    std::vector<uint32_t> rates;
    Screen chip;
    Console c({.on_display_mode = [&](uint32_t w, uint32_t h, uint32_t p, uint32_t f) { told.push_back({w, h, p, f}); }, .on_refresh_rate = [&](uint32_t r) { rates.push_back(r); }});
    c.bridge.attach(kGfxBase, kGfxSize, chip);
    const auto set = [&](uint32_t word, uint32_t format, uint32_t pitch, uint32_t picture) { return c.call("AvSetDisplayMode", {kGfxBase, 0, word, format, pitch, picture}); };
    const auto option = [&](uint32_t number, uint32_t value) { c.call("AvSendTVEncoderOption", {kGfxBase, number, value, 0}); };

    CHECK_EQ(set(0x88070701, 0x12, 2560, 0x03C00000), 0u);  // done at once: a title calls until it gets 0
    const Told progressive{640, 480, 2560, 0x12}, pal{640, 480, 1280, 0x11}, dark{0, 0, 0, 0};
    CHECK(told.size() == 1 && told[0] == progressive && rates.size() == 1 && rates[0] == 60);
    CHECK(chip.written.size() == 1 && chip.written[0].first == 0x600800 && chip.written[0].second == 0x03C00000);
    set(0x44030307, 0x11, 1280, 0x100000);
    CHECK(told.size() == 2 && told[1] == pal && rates.size() == 2 && rates[1] == 50);

    option(9, 1);                                           // dark, and the same picture again
    CHECK(told.size() == 3 && told[2] == dark);
    option(9, 1);
    CHECK_EQ(told.size(), size_t(3));
    option(9, 0);
    CHECK(told.size() == 4 && told[3] == pal);
    option(9, 1);
    set(0x44030307, 0x11, 1280, 0x200000);                  // a mode is set on an encoder that starts again
    CHECK(told.size() == 6 && told[5] == pal && rates.size() == 2);
    option(9, 0);
    CHECK_EQ(told.size(), size_t(6));

    set(0, 0, 0, 0);
    CHECK(told.back() == dark);
    set(0x04010901, 0x12, 2560, 0);
    CHECK(told.back() == dark && c.said("no size is known for mode 04010901"));
}

TEST_CASE(options) {
    Console c;
    const uint32_t result = c.memory(4);
    const auto ask = [&](uint32_t number) { c.word(result) = 0xCCCCCCCC; c.call("AvSendTVEncoderOption", {kGfxBase, number, 0, result}); return c.word(result); };
    CHECK_EQ(ask(6), 0x005F0104u);                          // component cable, NTSC-M, 60 Hz, and all that SystemConfig::video says
    CHECK_EQ(ask(13), 0u);
    c.call("AvSetDisplayMode", {kGfxBase, 0, 0x880B0A02, 0x12, 5120, 0});
    CHECK_EQ(ask(13), 0x880B0A02u);
    ask(12);
    CHECK_EQ(ask(13), 0u);
    for (const uint32_t number : {5u, 16u, 17u}) CHECK_EQ(ask(number), 0u);
    CHECK(ask(15) <= 1);
    for (const uint32_t number : {1u, 2u, 3u, 4u, 10u, 18u, 19u}) CHECK_EQ(ask(number), 0xCCCCCCCCu);
    CHECK(!c.said("is not known"));
    ask(77);
    CHECK(c.said("option 77 is not known"));

    // A television of another region, with another cable, whose owner has set it to letterbox
    Console other({.video = 0x00100000, .av_region = 0x00800300, .av_pack = 3});
    const uint32_t there = other.memory(4);
    other.call("AvSendTVEncoderOption", {kGfxBase, 6, 0, there});
    CHECK_EQ(other.word(there), 0x00900303u);
    // What the title saves counts at once.
    other.word(there) = 0x00010000;
    CHECK_EQ(other.call("ExSaveNonVolatileSetting", {8, 4, there, 4}), 0u);
    other.call("AvSendTVEncoderOption", {kGfxBase, 6, 0, there});
    CHECK_EQ(other.word(there), 0x00810303u);
}

// The half of an interlaced picture that is on the screen changes with each of its 60 beginnings a second.
static uint32_t fields(X86Context&, uint32_t) {
    Console& c = *t_console;
    X86Context& ctx = c.bridge.processor().current().ctx;
    const uint32_t result = c.memory(4);
    c.call(ctx, "AvSetDisplayMode", {kGfxBase, 0, 0x04010101, 0x12, 2560, 0});
    uint32_t last = 2, changes = 0;
    for (int n = 0; n < 1000; ++n) {
        c.call(ctx, "AvSendTVEncoderOption", {kGfxBase, 15, 0, result});
        changes += c.word(result) != last;
        last = c.word(result);
        c.bridge.processor().block(c.clock.now() + 1'000'000);
    }
    CHECK(changes >= 59 && changes <= 61);
    return 0;
}
TEST_CASE(halves) {
    Running c;
    CHECK_EQ(c.run<&fields>(), 0);
}

TEST_CASE(filters) {
    Console c;
    const auto option = [&](uint32_t number, uint32_t value) { c.call("AvSendTVEncoderOption", {kGfxBase, number, value, 0}); };
    const auto& encoder = c.k.state<hal::Smbus>().encoder;
    c.call("HalWriteSMBusValue", {0x8A, 0xC8, 0, 0x80});
    option(11, 0);
    CHECK_EQ(encoder[0xC8], 0xC0);
    option(11, 2);
    CHECK(encoder[0xC8] == 0x92 && encoder[0x34] == 0);
    option(11, 5);
    CHECK(encoder[0xC8] == 0x80 && encoder[0x34] == 0x80);
    c.call("HalWriteSMBusValue", {0x8A, 0x96, 0, 0xF3});
    option(14, 1);
    CHECK_EQ(encoder[0x96], 0x13);
    option(14, 0);
    CHECK_EQ(encoder[0x96], 0x03);
}

TEST_CASE(saved_address) {
    Console c;
    CHECK_EQ(c.call("AvGetSavedDataAddress"), 0u);
    c.call("AvSetSavedDataAddress", {0x83C00000});
    CHECK_EQ(c.call("AvGetSavedDataAddress"), 0x83C00000u);
    c.call("AvSetSavedDataAddress", {0});
    CHECK_EQ(c.call("AvGetSavedDataAddress"), 0u);
}

TEST_MAIN_BEGIN
    RUN(words);
    RUN(shown);
    RUN(options);
    RUN(halves);
    RUN(filters);
    RUN(saved_address);
TEST_MAIN_END
