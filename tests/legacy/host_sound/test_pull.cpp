// The device leads: blocks of the console's size, whatever the device asks for.
#include "by_hand.hpp"
#include "resample/resampler.hpp"
#include "tone.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <limits>
#include <memory>
#include <span>
#include <thread>
#include <vector>

using namespace nue::legacy::host_sound;

namespace {
// Frame n of the console is n + 1 on the left and its opposite on the right: every frame says which one it is.
struct Counting {
    uint32_t frames = 0, blocks = 0, wrong = 0, size = 0;
    Pull::Fill fill() {
        return [this](std::span<float> block) {
            ++blocks;
            if (block.size() != size_t(size) * 2) ++wrong;
            for (size_t i = 0; i + 1 < block.size(); i += 2) { ++frames; block[i] = float(frames); block[i + 1] = -float(frames); }
        };
    }
};
}  // namespace

TEST_CASE(blocks_whole_and_in_order) {
    for (const uint32_t size : {256u, 144u, 1u, 5000u}) {
        for (const uint32_t request : {1u, 7u, 100u, 256u, 480u, 1000u, 4096u}) {
            ByHand device;
            Counting console;
            console.size = size;
            const auto pull = Pull::create({2, 48000}, size, console.fill());
            CHECK(pull != nullptr);
            if (!pull) return;
            CHECK_EQ(console.blocks, 0u);                   // nothing before start()
            pull->start();
            std::vector<float> heard;
            for (uint32_t n = 0; n < 9000; n += request) device.render(request, heard);
            uint32_t out_of_place = 0;
            for (size_t i = 0; i < heard.size() / 2; ++i) out_of_place += heard[2 * i] != float(i + 1) || heard[2 * i + 1] != -float(i + 1);
            CHECK_EQ(out_of_place, 0u);
            CHECK_EQ(console.wrong, 0u);
            const uint32_t used = uint32_t(heard.size() / 2);
            CHECK(console.frames >= used && console.frames <= used + size + 1);             // no block before it is needed (the mixer looks one frame ahead)
        }
    }
}

TEST_CASE(a_pause_keeps_the_rest_of_a_block) {
    ByHand device;
    Counting console;
    console.size = 256;
    const auto pull = Pull::create({2, 48000}, 256, console.fill());
    std::vector<float> heard;
    device.render(100, heard);
    CHECK_EQ(console.blocks, 0u);
    for (int round = 0; round < 6; ++round) {
        pull->start();
        device.render(100, heard);
        pull->stop();
        const uint32_t blocks = console.blocks;
        const size_t before = heard.size();
        device.render(500, heard);
        CHECK_EQ(console.blocks, blocks);
        CHECK(std::all_of(heard.begin() + int(before) + 2, heard.end(), [](float x) { return x == 0; }));       // but for the frame that the mixer had already
    }
    float expected = 1;
    for (size_t i = 0; i < heard.size(); i += 2) {
        if (!heard[i]) continue;
        CHECK_EQ(heard[i], expected);
        expected += 1;
    }
    CHECK(expected >= 599 && expected <= 602);
}

TEST_CASE(stop_from_the_console_itself) {
    ByHand device;
    std::unique_ptr<Pull> pull;
    Counting console;
    console.size = 256;
    pull = Pull::create({2, 48000}, 256, [&, make = console.fill()](std::span<float> block) {
        make(block);
        if (console.blocks == 3) pull->stop();
    });
    pull->start();
    std::vector<float> heard = device.render(4000);
    CHECK_EQ(console.blocks, 3u);
    CHECK_EQ(heard.back(), 0.0f);
    pull->start();                                          // goes on where it was, also in the middle of that block
    device.render(1000, heard);
    CHECK(console.blocks > 3);
    float expected = 1;
    for (size_t i = 0; i < heard.size(); i += 2) {
        if (!heard[i]) continue;
        CHECK_EQ(heard[i], expected);
        expected += 1;
    }
    CHECK(expected > 1500 && expected < 1520);              // 512 and what the mixer had taken of the third block, and 1000 more
}

TEST_CASE(another_rate) {
    struct Case { uint32_t from, to, tone; };
    for (const Case c : {Case{48000, 44100, 1000}, Case{48000, 44100, 15000}, Case{32000, 48000, 1000}, Case{32000, 48000, 12000}, Case{48000, 96000, 5000}, Case{96000, 48000, 3000}}) {
        ByHand device(c.to);
        uint64_t frame = 0;
        const auto pull = Pull::create({1, c.from}, 256, [&](std::span<float> block) { for (float& x : block) x = float(0.5 * std::sin(kTurn * c.tone * double(frame++) / c.from)); });
        pull->start();
        const std::vector<float> heard = channel(device.render(c.to / 4), 2, 0);
        const Tone t = fit(std::span(heard).subspan(1000), double(c.tone) / c.to);
        CHECK_NEAR(t.level, 0.5, 0.005);
        CHECK(t.rest < -65);
        CHECK(std::fabs(double(frame) - c.from / 4.0) < 300);
        CHECK_EQ(pull->latency_frames(), Resampler::kDelay);
    }
}

TEST_CASE(what_is_left_out_is_silent) {
    ByHand device;
    int blocks = 0;
    const auto pull = Pull::create({2, 48000}, 256, [&](std::span<float> block) {
        if (++blocks == 1) std::fill(block.begin(), block.end(), 0.25f);
        else if (blocks == 2) std::fill(block.begin(), block.begin() + 100, 0.5f);
        else { block[0] = std::numeric_limits<float>::infinity(); block[1] = 1; block[2] = std::numeric_limits<float>::quiet_NaN(); block[3] = 2; }
    });
    pull->start();
    const std::vector<float> heard = device.render(1000);
    CHECK_EQ(std::count(heard.begin(), heard.end(), 0.25f), 512);
    CHECK_EQ(std::count(heard.begin(), heard.end(), 0.5f), 100);
    CHECK(heard[1024] == 0 && heard[1025] == 1 && heard[1026] == 0 && heard[1027] == 2);
    CHECK(std::all_of(heard.begin(), heard.end(), [](float x) { return std::isfinite(x); }));
}

TEST_CASE(channels) {
    ByHand device(48000, 6);
    CHECK_EQ(output_channels(), 6u);
    const auto sound = [](std::span<float> block) { for (size_t i = 0; i < block.size(); ++i) block[i] = float(1 << (i % 4)); };
    const auto four = Pull::create({4, 48000}, 256, sound);
    four->start();
    std::vector<float> heard = device.render(16);
    const float back_pair[6] = {1, 2, 0, 0, 4, 8};
    CHECK(std::equal(back_pair, back_pair + 6, heard.begin()) && std::equal(back_pair, back_pair + 6, heard.end() - 6));
    four->stop();
    const auto one = Pull::create({1, 48000}, 256, [](std::span<float> block) { std::fill(block.begin(), block.end(), 0.5f); });
    one->start();
    heard = device.render(300);
    const float both[6] = {0.5f, 0.5f, 0, 0, 0, 0};
    CHECK(std::equal(both, both + 6, heard.end() - 6));
}

TEST_CASE(formats) {
    ByHand device;
    const auto fill = [](std::span<float>) {};
    for (const uint32_t channels : {1u, 2u, 4u, 6u, 8u}) CHECK(Pull::create({channels, 48000}, 256, fill) != nullptr);
    for (const uint32_t channels : {0u, 3u, 5u, 7u, 9u}) CHECK(Pull::create({channels, 48000}, 256, fill) == nullptr);
    CHECK(Pull::create({2, 0}, 256, fill) == nullptr);
    CHECK(Pull::create({2, 1000000}, 256, fill) == nullptr);
    CHECK(Pull::create({2, 48000}, 0, fill) == nullptr);
    CHECK(Pull::create({2, 48000}, 256, nullptr) == nullptr);
    const auto pull = Pull::create({2, 48000}, 256, fill);
    CHECK_EQ(pull->latency_frames(), 0u);                   // a mixer by hand has no device behind it
}

// After stop(), and after the end of a Pull, nobody is in its `fill`, though the device goes on asking.
TEST_CASE(stop_and_end_while_the_device_asks) {
    ByHand device;
    std::atomic<bool> over{false}, allowed{false};
    std::atomic<int> late{0}, asked{0};
    std::thread asks([&] { std::vector<float> out(512); while (!over) {
        nue_mixer_render(device.mixer, out.data(), 256);
        std::this_thread::sleep_for(std::chrono::microseconds(20));          // or the others hardly ever get the mixer
    } });
    for (int round = 0; round < 100; ++round) {
        {
            const auto pull = Pull::create({2, 48000}, 32, [&](std::span<float> block) {
                if (!allowed) ++late;
                std::this_thread::yield();
                for (float& x : block) x = 1;
                if (!allowed) ++late;
                ++asked;
            });
            for (int part = 0; part < 3; ++part) {
                allowed = true;
                const int before = asked;
                pull->start();
                while (asked == before) std::this_thread::yield();
                if (part == 2 && round % 2) break;          // it ends in the middle of its work
                pull->stop();
                allowed = false;
                std::this_thread::yield();
            }
        }
        allowed = false;
    }
    over = true;
    asks.join();
    CHECK_EQ(late.load(), 0);
}

TEST_MAIN_BEGIN
RUN(blocks_whole_and_in_order);
RUN(a_pause_keeps_the_rest_of_a_block);
RUN(stop_from_the_console_itself);
RUN(another_rate);
RUN(what_is_left_out_is_silent);
RUN(channels);
RUN(formats);
RUN(stop_and_end_while_the_device_asks);
TEST_MAIN_END
