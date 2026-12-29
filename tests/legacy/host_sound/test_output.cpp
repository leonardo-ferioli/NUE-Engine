// Where the voices play: a clock where there is no device, one mixer for all of them, the port's own, and what happens when a mixer goes away.
#include "by_hand.hpp"
#include "nue/core.h"
#include "stage/stage.hpp"

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <memory>
#include <thread>
#include <vector>

using namespace nue::legacy::host_sound;
using Clock = std::chrono::steady_clock;
using std::chrono::milliseconds;

namespace {
// NUE with a device that nobody hears and that asks in real time, 480 frames at once.
struct Engine {
    bool ok = false;
    Engine() {
        nue_init_desc d;
        NUE_STRUCT_INIT(&d);
        d.api_version = NUE_API_VERSION;
        d.app_name = "host sound test";
        d.app_id = "host-sound-test";
        d.org_name = "NUE";
        d.backend = NUE_BACKEND_NULL;
        d.flags = NUE_INIT_HEADLESS | NUE_INIT_NO_LOG_FILE | NUE_INIT_NO_CRASH_HANDLER | NUE_INIT_NO_CONFIG_LOAD;
        d.log_level = NUE_LOG_WARN;
        ok = nue_init(&d) >= 0;
        if (!ok) std::printf("  nue_init: %s\n", nue_get_last_error_message());
    }
    ~Engine() { end(); }
    void end() { if (ok) nue_shutdown(); ok = false; }
};

// Is a console that follows the device asked for as much sound as time goes by? The machines that run this are shared, so it has a few tries.
bool at_the_right_pace(uint32_t rate, uint32_t block) {
    for (int attempt = 0; attempt < 10; ++attempt) {
        std::atomic<uint32_t> blocks{0};
        const auto pull = Pull::create({2, rate}, block, [&](std::span<float>) { ++blocks; });
        if (!pull) return false;
        pull->start();
        const auto deadline = Clock::now() + std::chrono::seconds(5);
        while (blocks < 3 && Clock::now() < deadline) std::this_thread::sleep_for(milliseconds(1));
        const uint32_t before = blocks;
        const auto start = Clock::now();
        std::this_thread::sleep_for(milliseconds(400));
        const uint32_t count = blocks - before;
        const double seconds = std::chrono::duration<double>(Clock::now() - start).count(), expected = seconds * rate / block;
        if (std::fabs(count - expected) <= 0.025 * rate / block + 1.5) return true;                  // two requests of the device, and one block
        std::printf("  %u blocks in %.3f s, and not %.1f\n", count, seconds, expected);
    }
    return false;
}
}  // namespace

// Before nue_init() there is no device either.
TEST_CASE(no_device) {
    CHECK_EQ(output_channels(), 2u);
    CHECK(at_the_right_pace(48000, 256));
    CHECK(at_the_right_pace(32000, 144));
    const auto push = Push::create({2, 48000}, 20);
    CHECK(push != nullptr);
    if (!push) return;
    push->push(std::vector<float>(2 * 4000, 0.1f));         // it is played though nobody hears it
    const auto deadline = Clock::now() + std::chrono::seconds(10);
    while (push->state().waiting && Clock::now() < deadline) std::this_thread::sleep_for(milliseconds(5));
    CHECK_EQ(push->state().waiting, 0u);
}

TEST_CASE(silent_wins_over_a_mixer) {
    ByHand device(48000, 6);
    set_silent(true);
    CHECK_EQ(output_channels(), 2u);
    CHECK(at_the_right_pace(48000, 256));                   // nobody renders the mixer by hand
    set_silent(false);
    CHECK_EQ(output_channels(), 6u);
    std::atomic<int> blocks{0};
    const auto pull = Pull::create({2, 48000}, 256, [&](std::span<float>) { ++blocks; });
    pull->start();
    device.render(1000);
    CHECK_EQ(blocks.load(), 4);
}

TEST_CASE(one_mixer_for_all) {
    set_silent(true);
    {
        const auto a = open_stage(), b = open_stage();
        CHECK(a && a == b && a->alive());
        CHECK_EQ(a->channels, 2u);
        CHECK_EQ(a->rate, 48000u);
        CHECK(a->delay() > 0 && a->request() > 0);
    }
    std::weak_ptr<Stage> now;
    { const auto a = open_stage(); now = a; }
    CHECK(now.expired());                                   // nobody plays: no mixer, no thread
    set_silent(false);
    ByHand device;
    const auto stage = open_stage();
    CHECK(stage && stage->mixer == device.mixer);
    // Two voices on it are heard together.
    const auto one = Pull::create({2, 48000}, 64, [](std::span<float> block) { for (float& x : block) x = 0.25f; });
    const auto two = Pull::create({2, 48000}, 100, [](std::span<float> block) { for (float& x : block) x = 0.125f; });
    one->start();
    two->start();
    device.render(100);
    CHECK_NEAR(device.render(100)[50], 0.375, 1e-6);
}

TEST_CASE(a_mixer_that_changes) {
    auto first = std::make_unique<ByHand>();
    int blocks = 0;
    const auto pull = Pull::create({2, 48000}, 100, [&](std::span<float>) { ++blocks; });
    pull->start();
    {
        ByHand second;                                      // for the voices that come: this one stays where it is
        second.render(300);
        CHECK_EQ(blocks, 0);
        first->render(250);
        CHECK_EQ(blocks, 3);
    }
    // The port ends its mixer before the voice on it, and forgets to say so.
    nue_mixer mixer = nullptr;
    nue_mixer_desc d;
    NUE_STRUCT_INIT(&d);
    d.flags = NUE_MIXER_MANUAL;
    CHECK(nue_mixer_create(&d, &mixer) >= 0);
    set_mixer(mixer);
    auto left = Push::create({2, 48000});
    CHECK(left != nullptr);
    nue_mixer_destroy(mixer);
    left->push(std::vector<float>(512, 0.5f));
    left->set_level(0, 0);
    CHECK_EQ(left->state().waiting, 256u);                  // nobody plays it
    left.reset();
    const auto stage = open_stage();                        // the next one has a mixer that lives
    CHECK(stage && stage->alive());
    set_mixer(nullptr);
}

TEST_CASE(device) {
    Engine engine;
    CHECK(engine.ok);
    if (!engine.ok) return;
    CHECK(output_channels() == 2 || output_channels() == 6 || output_channels() == 8);
    const auto stage = open_stage();
    CHECK(stage != nullptr);
    if (!stage) return;
    CHECK(nue_mixer_get_stream(stage->mixer) != nullptr);   // a device, and not the clock
    CHECK_EQ(stage->channels, output_channels());
    CHECK(at_the_right_pace(48000, 256));
    CHECK(at_the_right_pace(32000, 256));
    const auto pull = Pull::create({2, 48000}, 256, [](std::span<float>) {});
    CHECK(pull && pull->latency_frames() < 48000);

    // A console in real time: 5 ms of sound every 5 ms for a second. The clocks of a shared machine are too rough for an exact count: what is pushed goes somewhere, and the ring
    // stays short.
    const auto push = Push::create({2, 48000}, 60);
    CHECK(push != nullptr);
    std::atomic<uint32_t> pushed{0};
    auto console = Ticker::start(5000000, [&, sound = std::vector<int16_t>(480, 1000)] { push->push(sound); pushed += 240; });
    std::this_thread::sleep_for(milliseconds(1000));
    console.reset();
    const Push::State s = push->state();
    CHECK(pushed > 24000);
    CHECK(s.waiting + s.lost <= pushed);
    CHECK(s.waiting <= 2 * 48000 * 60 / 1000);
    CHECK(s.ratio >= 0.995f && s.ratio <= 1.005f);
}

// The rule is that voices go before nue_shutdown(). A console that is late with it must not bring the port down.
TEST_CASE(a_voice_after_the_end) {
    Engine engine;
    std::atomic<int> blocks{0};
    auto pull = Pull::create({2, 48000}, 256, [&](std::span<float>) { ++blocks; });
    auto push = Push::create({1, 32000});
    CHECK(pull && push);
    if (!pull || !push) return;
    pull->start();
    engine.end();
    const int before = blocks;
    std::this_thread::sleep_for(milliseconds(50));
    CHECK_EQ(blocks.load(), before);
    push->push(std::vector<int16_t>(100));
    pull->stop();
    CHECK_EQ(pull->latency_frames(), 0u);
    pull.reset();
    push.reset();
    CHECK(at_the_right_pace(48000, 256));                   // and the next voice has a clock
}

TEST_MAIN_BEGIN
RUN(no_device);
RUN(silent_wins_over_a_mixer);
RUN(one_mixer_for_all);
RUN(a_mixer_that_changes);
RUN(device);
RUN(a_voice_after_the_end);
TEST_MAIN_END
