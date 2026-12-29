// Two clocks that do not agree, in a time that is only counted: ten minutes of it take a few seconds.
#include "by_hand.hpp"
#include "tone.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <vector>

using namespace nue::legacy::host_sound;

namespace {
struct Clocks {
    uint32_t rate = 48000, pushes = 256, asks = 480;        // frames, of the console and of the device
    double faster = 0;                                      // the console's clock against the device's
    double minutes = 10;
    uint32_t latency = 40;                                  // milliseconds
};

struct Outcome {
    double least = 1e9, most = 0, settled_least = 1e9, settled_most = 0;     // milliseconds in the ring before the device asks; settled: after the first minute
    double jump = 0;                                        // of the speed, from one request to the next
    double ratio = 0;                                       // in the last half minute, on average
    double step = 0;                                        // of the sound, against that of the tone
    Push::State state;
    uint64_t pushed = 0;
};

Outcome run(const Clocks& k) {
    ByHand device;
    const auto push = Push::create({2, k.rate}, k.latency);
    Outcome o;
    if (!push) return o;
    constexpr double kHertz = 300;
    std::vector<int16_t> sound(size_t(k.pushes) * 2);
    double turn = 0, speed = 1, ratios = 0;
    uint32_t asked = 0;
    float last = 0;
    const auto end = uint64_t(k.minutes * 60 * 48000);
    for (uint64_t now = 0; now < end; now += k.asks) {
        const double seconds = double(now) / 48000;
        while (double(o.pushed) <= seconds * k.rate * (1 + k.faster)) {
            for (uint32_t i = 0; i < k.pushes; ++i) {
                sound[2 * i] = sound[2 * i + 1] = int16_t(std::lround(16000 * std::sin(kTurn * turn)));
                turn += kHertz / k.rate;
                turn -= std::floor(turn);
            }
            push->push(sound);
            o.pushed += k.pushes;
        }
        const double waits = push->state().waiting * 1000.0 / k.rate;
        if (seconds > 1) { o.least = std::fmin(o.least, waits); o.most = std::fmax(o.most, waits); }
        if (seconds > 60) { o.settled_least = std::fmin(o.settled_least, waits); o.settled_most = std::fmax(o.settled_most, waits); }
        const std::vector<float> heard = device.render(k.asks);
        for (size_t i = 0; i < heard.size(); i += 2) {
            if (seconds > 1) o.step = std::fmax(o.step, std::fabs(double(heard[i]) - last));
            last = heard[i];
        }
        const double ratio = push->state().ratio;
        o.jump = std::fmax(o.jump, std::fabs(ratio - speed));
        speed = ratio;
        if (now + 30 * 48000 >= end) { ratios += ratio; ++asked; }
    }
    o.ratio = ratios / asked;
    o.step /= 16000.0 / 32768 * kTurn * kHertz / 48000;
    o.state = push->state();
    return o;
}

void near_its_length(const Clocks& k) {
    const Outcome o = run(k);
    CHECK_EQ(o.state.lost, uint64_t(0));
    CHECK_EQ(o.state.silent, uint64_t(0));
    CHECK(o.least > 25 && o.most < 60);                     // while it learns how far the clocks are apart
    CHECK(o.settled_least > 37 && o.settled_most < 48);     // afterwards: 40, and what one push and one request move it by
    CHECK_NEAR(o.ratio, 1 + k.faster, 5e-5);
    CHECK(o.jump < 1e-4);                                   // a sixth of a hundredth of a semitone
    CHECK(o.step < 1.02);                                   // ten minutes of a tone without a break
}
}  // namespace

TEST_CASE(console_too_fast) { near_its_length({48000, 256, 480, 0.003, 10}); }
TEST_CASE(console_too_slow) { near_its_length({48000, 256, 480, -0.003, 10}); }
TEST_CASE(clocks_agree) { near_its_length({48000, 256, 480, 0, 2}); }

TEST_CASE(hardly_to_be_held) {
    for (const double faster : {0.0045, -0.0045}) {
        const Outcome o = run({32000, 640, 1024, faster, 3, 60});
        CHECK_EQ(o.state.lost, uint64_t(0));
        CHECK_EQ(o.state.silent, uint64_t(0));
        CHECK(o.settled_least > 50 && o.settled_most < 85);
        CHECK_NEAR(o.ratio, 1 + faster, 3e-4);
        CHECK(o.step < 1.02);
    }
}

// The shortest ring that this module makes, 18 ms for these two, holds everything that the speed can hold.
TEST_CASE(shortest_ring) {
    for (const double faster : {0.0049, -0.0049}) {
        const Outcome o = run({48000, 144, 480, faster, 3, 1});
        CHECK_EQ(o.state.lost, uint64_t(0));
        CHECK_EQ(o.state.silent, uint64_t(0));
        CHECK(o.least > 11 && o.most < 34);
        CHECK(o.settled_least > 16 && o.settled_most < 28);
        CHECK(o.step < 1.02);
    }
}

// More than half a percent is not two clocks that do not agree, but a console that runs too fast or too slow: it is heard at its limit, and what is too much or missing counted.
TEST_CASE(not_to_be_held) {
    const Outcome fast = run({48000, 256, 480, 0.02, 2});
    CHECK_NEAR(fast.ratio, 1.005, 1e-3);
    CHECK_NEAR(double(fast.state.lost) / double(fast.pushed), 0.0147, 0.002);
    CHECK_EQ(fast.state.silent, uint64_t(0));
    CHECK(fast.most <= 80);
    const Outcome slow = run({48000, 256, 480, -0.02, 2});
    CHECK(slow.ratio < 0.9975 && slow.ratio > 0.9949);
    CHECK_EQ(slow.state.lost, uint64_t(0));
    CHECK(slow.state.silent > 48000 && slow.state.silent < 48000 * 3);       // 2.4 seconds of 120 were never made, and the speed makes up for a part
}

TEST_MAIN_BEGIN
RUN(console_too_fast);
RUN(console_too_slow);
RUN(clocks_agree);
RUN(hardly_to_be_held);
RUN(shortest_ring);
RUN(not_to_be_held);
TEST_MAIN_END
