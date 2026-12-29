// The console leads: what it pushes is heard after the wanted delay, whole, and what goes wrong is counted and does not click.
#include "by_hand.hpp"
#include "tone.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <memory>
#include <span>
#include <vector>

using namespace nue::legacy::host_sound;

namespace {
// A console that makes a tone at its own rate, without a break when the rate changes.
struct Playing {
    double turn = 0, hertz = 500, level = 0.5;
    uint32_t rate = 48000, channels = 2;
    uint64_t made = 0;
    void push(Push& to, uint32_t frames) {
        std::vector<float> sound(size_t(frames) * channels);
        for (uint32_t f = 0; f < frames; ++f) {
            for (uint32_t c = 0; c < channels; ++c) sound[size_t(f) * channels + c] = float(level * std::sin(kTurn * turn));
            turn += hertz / rate;
            turn -= std::floor(turn);
        }
        made += frames;
        to.push(sound);
    }
};
double slope(double level, double hertz) { return level * kTurn * hertz / 48000; }
double bend(double level, double hertz) { return slope(level, hertz) * kTurn * hertz / 48000; }
// What a break may add to the slope of the tone: twice its level, over the 128 frames that take the step out.
double mended(double level) { return 2 * level / 128; }
}  // namespace

TEST_CASE(begins_when_the_ring_has_its_length) {
    ByHand device;
    const auto push = Push::create({2, 48000}, 40);
    CHECK(push != nullptr);
    if (!push) return;
    const std::vector<float> steady(512, 0.5f);
    std::vector<float> heard;
    CHECK_EQ(push->state().waiting, 0u);
    for (int i = 1; i <= 7; ++i) {                          // 1920 frames are 40 ms, 7 pushes are 1792
        push->push(steady);
        CHECK_EQ(push->state().waiting, uint32_t(i) * 256);
        heard = device.render(100);
        CHECK(std::all_of(heard.begin(), heard.end(), [](float x) { return x == 0; }));
    }
    CHECK_EQ(push->state().waiting, 1792u);
    push->push(steady);
    heard = device.render(480);
    CHECK(push->state().waiting < 2048 - 470 && push->state().waiting > 2048 - 490);
    CHECK_EQ(heard[0], 0.0f);
    CHECK_NEAR(heard[2 * 300], 0.5, 1e-5);
    CHECK_NEAR(heard[2 * 479 + 1], 0.5, 1e-5);
    CHECK_EQ(push->state().silent, uint64_t(0));            // waiting for the first sound is no fault
    CHECK_EQ(push->state().lost, uint64_t(0));
    CHECK_NEAR(push->state().ratio, 1.0, 1e-4);
}

TEST_CASE(whole_numbers_and_floats) {
    std::vector<float> heard[2];
    for (int floats = 0; floats < 2; ++floats) {
        ByHand device;
        const auto push = Push::create({2, 32000});
        uint32_t seed = 1;
        for (int i = 0; i < 60; ++i) {
            std::vector<int16_t> whole(320);
            for (int16_t& x : whole) { seed = seed * 1664525 + 1013904223; x = int16_t(seed >> 16); }
            std::vector<float> same;
            for (const int16_t x : whole) same.push_back(float(x) / 32768);
            if (floats) push->push(same); else push->push(whole);
            device.render(240, heard[floats]);
        }
    }
    CHECK(heard[0] == heard[1]);
    CHECK(*std::max_element(heard[0].begin(), heard[0].end()) > 0.5f);
}

TEST_CASE(a_ramp_stays_a_ramp) {
    for (const uint32_t rate : {48000u, 32000u, 44100u, 96000u}) {
        ByHand device;
        const auto push = Push::create({1, rate});
        std::vector<float> heard;
        float next = 0;
        const uint32_t each = rate / 200;
        for (int i = 0; i < 60; ++i) {
            std::vector<float> ramp(each);
            for (float& x : ramp) { x = next; next += 0.25f; }
            push->push(ramp);
            device.render(240, heard);
        }
        const std::vector<float> left = channel(heard, 2, 0);
        CHECK(left == channel(heard, 2, 1));                // one channel is heard on both sides, as loud as it is
        const double slope = 0.25 * rate / 48000;
        size_t first = 0;
        while (first < left.size() && left[first] == 0) ++first;
        first += 600;                                       // the speed and the curve have settled by then
        CHECK(first < 5000);
        double steepest = 0, flattest = 1e9;
        for (size_t i = first; i < left.size(); ++i) { const double d = double(left[i]) - left[i - 1]; steepest = std::fmax(steepest, d); flattest = std::fmin(flattest, d); }
        CHECK(steepest < slope * 1.02 && flattest > slope * 0.98);
        CHECK_NEAR((double(left.back()) - left[first]) / double(left.size() - 1 - first), slope, slope * 0.005);
        CHECK_EQ(push->state().silent + push->state().lost, uint64_t(0));
    }
}

TEST_CASE(too_much) {
    ByHand device;
    const auto push = Push::create({2, 48000}, 40);
    Playing console;
    std::vector<float> heard;
    for (int i = 0; i < 20; ++i) { console.push(*push, 256); device.render(256, heard); }
    CHECK_EQ(push->state().lost, uint64_t(0));
    const uint64_t played = console.made - push->state().waiting;
    for (int i = 0; i < 100; ++i) {
        console.push(*push, 256);
        CHECK(push->state().waiting <= 2 * 1920);
        CHECK_EQ(played + push->state().waiting + push->state().lost, console.made);        // every frame is played, waits or is counted
    }
    CHECK(push->state().lost > 256 * 80);
    for (int i = 0; i < 40; ++i) { device.render(256, heard); console.push(*push, 256); }
    CHECK(push->state().waiting > 1000 && push->state().waiting < 4000);
    CHECK_EQ(push->state().silent, uint64_t(0));
    CHECK(steepest(channel(heard, 2, 0)) < slope(0.5, 500) + mended(0.5));    // where something is missing there is no click: without the mending it would be 0.4
    // More at once than the ring has room for: the end of it stays.
    const uint64_t lost = push->state().lost;
    console.push(*push, 500000);
    CHECK(push->state().lost > lost + 400000);
    CHECK(push->state().waiting <= 16384);
}

TEST_CASE(too_little) {
    ByHand device;
    const auto push = Push::create({2, 48000}, 40);
    Playing console;
    console.level = 0.8;
    std::vector<float> heard;
    for (int i = 0; i < 50; ++i) { console.push(*push, 256); device.render(256, heard); }
    const uint32_t left = push->state().waiting;
    CHECK(left > 1000);
    device.render(left + 4800, heard);
    CHECK_EQ(push->state().waiting, 0u);
    CHECK(push->state().silent > 4700 && push->state().silent < 4900);
    CHECK(std::all_of(heard.end() - 2000, heard.end(), [](float x) { return x == 0; }));
    // Four pushes are not enough to go on, eight are.
    for (int i = 0; i < 4; ++i) console.push(*push, 256);
    std::vector<float> after = device.render(256);
    CHECK(std::all_of(after.begin(), after.end(), [](float x) { return x == 0; }));
    heard.insert(heard.end(), after.begin(), after.end());
    const uint64_t silent = push->state().silent;
    for (int i = 0; i < 4; ++i) console.push(*push, 256);
    after = device.render(256);
    CHECK(std::any_of(after.begin(), after.end(), [](float x) { return x != 0; }));
    CHECK_EQ(push->state().silent, silent);
    heard.insert(heard.end(), after.begin(), after.end());
    for (int i = 0; i < 20; ++i) { console.push(*push, 256); device.render(256, heard); }
    CHECK_EQ(push->state().silent, silent);
    CHECK_EQ(push->state().lost, uint64_t(0));
    CHECK(steepest(channel(heard, 2, 1)) < slope(0.8, 500) + mended(0.8));    // neither its end nor its beginning clicks: 0.7 without the mending
}

TEST_CASE(a_short_sound_is_heard) {
    ByHand device;
    const auto push = Push::create({2, 48000}, 40);
    Playing console;
    console.push(*push, 480);                               // 10 ms, and nothing more
    const std::vector<float> early = device.render(1800), late = device.render(1000);
    CHECK(std::all_of(early.begin(), early.end(), [](float x) { return x == 0; }));
    CHECK(*std::max_element(late.begin(), late.end()) > 0.45f);
    CHECK_EQ(push->state().waiting, 0u);
}

TEST_CASE(levels) {
    ByHand device;
    const auto push = Push::create({2, 48000}, 40);
    const std::vector<float> steady(512, 0.5f);
    std::vector<float> heard;
    const auto go_on = [&](int times) { heard.clear(); for (int i = 0; i < times; ++i) { push->push(steady); device.render(256, heard); } };
    go_on(20);
    CHECK_NEAR(heard[heard.size() - 2], 0.5, 1e-5);
    push->set_level(1, 0.25f);
    go_on(4);
    CHECK_NEAR(heard[heard.size() - 1], 0.125, 1e-5);
    const std::vector<float> right = channel(heard, 2, 1);
    CHECK(right[1] < 0.5f && right[1] > 0.49f);             // at once, but not with a jump (the mixer had the frame before it already)
    for (size_t i = 1; i < right.size(); ++i) CHECK(right[i] <= right[i - 1] + 1e-5 && right[i - 1] - right[i] < 0.0021);
    for (size_t i = 0; i < heard.size(); i += 2) CHECK_NEAR(heard[i], 0.5, 1e-5);
    push->set_level(0, std::numeric_limits<float>::quiet_NaN());             // no number: as it was
    go_on(4);
    CHECK_EQ(heard[heard.size() - 2], 0.0f);
    CHECK_NEAR(heard[heard.size() - 1], 0.125, 1e-5);
    push->set_level(-3, 2);
    go_on(8);
    CHECK_EQ(heard[heard.size() - 2], 0.0f);
    CHECK_NEAR(heard[heard.size() - 1], 1.0, 1e-5);
}

// One channel has no side of its own, and is still louder on the side that is louder.
TEST_CASE(levels_of_one_channel) {
    ByHand device;
    const auto push = Push::create({1, 48000}, 40);
    push->set_level(0.5f, 0.125f);
    const std::vector<float> steady(256, 1.0f);
    std::vector<float> heard;
    for (int i = 0; i < 20; ++i) { push->push(steady); device.render(256, heard); }
    CHECK_NEAR(heard[heard.size() - 2], 0.5, 1e-5);
    CHECK_NEAR(heard[heard.size() - 1], 0.125, 1e-5);
}

TEST_CASE(another_rate_in_the_middle) {
    ByHand device;
    const auto push = Push::create({2, 32000}, 40);
    Playing console;
    std::vector<float> heard;
    const auto play = [&](uint32_t rate, uint32_t milliseconds) {
        console.rate = rate;
        push->set_rate(rate);
        for (uint32_t t = 0; t < milliseconds; t += 5) { console.push(*push, rate / 200); device.render(240, heard); }
    };
    play(32000, 500);
    const size_t change = heard.size() / 2 + 1920;
    play(48000, 500);
    const std::vector<float> left = channel(heard, 2, 0);
    const std::span<const float> sound(left);
    CHECK_NEAR(turns_of(sound.subspan(4000, change - 5000)) * 48000, 500, 3);              // half a percent is 2.5
    CHECK_NEAR(turns_of(sound.subspan(change + 1000)) * 48000, 500, 3);
    CHECK(sharpest(sound.subspan(4000)) < 2 * bend(0.5, 500));               // the change cannot be told from the tone itself
    CHECK(steepest(sound.subspan(4000)) < 1.1 * slope(0.5, 500));
    for (int i = 0; i < 40; ++i) { play(48000, 5); play(32000, 5); play(22050, 20); play(96000, 5); }
    CHECK(steepest(channel(heard, 2, 0)) < 1.25 * slope(0.5, 500));
    CHECK_EQ(push->state().lost + push->state().silent, uint64_t(0));
    push->set_rate(0);                                      // refused, and nothing changes
    play(48000, 100);
    CHECK_NEAR(turns_of(std::span<const float>(channel(heard, 2, 0)).last(3000)) * 48000, 500, 3);
}

// Films give their sound in buffers that are longer than the delay that was asked for.
TEST_CASE(long_pushes) {
    ByHand device;
    const auto push = Push::create({2, 32000}, 40);
    Playing console;
    console.rate = 32000;
    std::vector<float> heard;
    uint64_t rendered = 0;
    const auto play = [&](uint32_t frames, uint32_t milliseconds) {
        const uint64_t end = rendered + milliseconds * 48;
        for (uint64_t pushed = 0, from = rendered; rendered < end; rendered += 480) {
            while (pushed * 48000 / 32000 <= rendered - from) { console.push(*push, frames); pushed += frames; }
            device.render(480, heard);
        }
    };
    play(3200, 10000);                                      // 100 ms
    CHECK_EQ(push->state().lost + push->state().silent, uint64_t(0));
    const uint32_t before = push->state().waiting;
    play(160, 40000);                                       // back to 5 ms: the delay shrinks again
    CHECK_EQ(push->state().silent, uint64_t(0));
    CHECK(before > 1900 && push->state().waiting < 1600);
    CHECK(sharpest(std::span<const float>(channel(heard, 2, 0)).subspan(14000)) < 1.2 * bend(0.5, 500));       // whole from the first sound to the last
}

TEST_CASE(formats) {
    ByHand device(48000, 8);
    for (const uint32_t channels : {1u, 2u, 4u, 6u, 8u}) CHECK(Push::create({channels, 48000}) != nullptr);
    for (const uint32_t channels : {0u, 3u, 5u, 7u, 9u}) CHECK(Push::create({channels, 48000}) == nullptr);
    CHECK(Push::create({2, 999}) == nullptr);
    CHECK(Push::create({2, 48000}, 0) != nullptr);
    const auto push = Push::create({8, 48000}, 20);
    push->push(std::span<const float>());                   // nothing, and less than one frame
    push->push(std::vector<float>(7, 1.0f));
    CHECK_EQ(push->state().waiting, 0u);
    std::vector<float> eight(8 * 512);
    for (size_t i = 0; i < eight.size(); ++i) eight[i] = float(i % 8 + 1);
    eight[8 * 100 + 3] = std::numeric_limits<float>::infinity();
    std::vector<float> heard;
    for (int i = 0; i < 8; ++i) { push->push(eight); device.render(512, heard); }
    for (size_t c = 0; c < 8; ++c) CHECK_NEAR(heard[heard.size() - 8 + c], double(c + 1), 1e-4);
    CHECK(std::all_of(heard.begin(), heard.end(), [](float x) { return std::isfinite(x); }));
}

TEST_MAIN_BEGIN
RUN(begins_when_the_ring_has_its_length);
RUN(whole_numbers_and_floats);
RUN(a_ramp_stays_a_ramp);
RUN(too_much);
RUN(too_little);
RUN(a_short_sound_is_heard);
RUN(levels);
RUN(levels_of_one_channel);
RUN(another_rate_in_the_middle);
RUN(long_pushes);
RUN(formats);
TEST_MAIN_END
