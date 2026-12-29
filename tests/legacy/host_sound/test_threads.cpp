// Everybody at once: the console's thread, the mix thread, and a third one that turns the levels and reads the counters, while voices come and go.
#include "by_hand.hpp"

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <memory>
#include <thread>
#include <vector>

using namespace nue::legacy::host_sound;

namespace {
// A device that asks as fast as it can, on a thread of its own.
struct Asking {
    ByHand device;
    std::atomic<bool> over{false};
    std::atomic<uint32_t> wrong{0};
    std::thread thread{[this] {
        std::vector<float> out(2 * 480);
        while (!over) {
            if (nue_mixer_render(device.mixer, out.data(), 480) < 0) ++wrong;
            for (const float x : out) wrong += !(std::fabs(x) <= 1.001f);
            std::this_thread::yield();
        }
    }};
    ~Asking() { over = true; thread.join(); }
};
}  // namespace

TEST_CASE(push_and_play) {
    Asking asking;
    for (int round = 0; round < 30; ++round) {
        const auto push = Push::create({2, 48000}, 10);
        CHECK(push != nullptr);
        if (!push) return;
        std::atomic<bool> over{false};
        std::atomic<uint32_t> wrong{0};
        std::thread looks([&] {
            uint64_t lost = 0, silent = 0;
            while (!over) {
                const Push::State s = push->state();
                wrong += s.lost < lost || s.silent < silent || !(s.ratio >= 0.995f && s.ratio <= 1.005f) || s.waiting > 65536;
                lost = s.lost;
                silent = s.silent;
                push->set_level(float(silent % 2), 1);
                std::this_thread::yield();
            }
        });
        const std::vector<float> steady(2 * 256, 0.5f);
        const std::vector<int16_t> whole(2 * 144, 16384);
        for (int i = 0; i < 400; ++i) {
            if (i % 2) push->push(steady); else push->push(whole);
            if (i % 50 == 0) push->set_rate(i % 100 ? 32000 : 48000);
            if (i % 8 == 0) std::this_thread::yield();
        }
        over = true;
        looks.join();
        CHECK_EQ(wrong.load(), 0u);
    }                                                       // the voice ends while it plays
    CHECK_EQ(asking.wrong.load(), 0u);
}

// Several consoles' voices made and ended from several threads on the one mixer.
TEST_CASE(come_and_go) {
    set_silent(true);
    std::atomic<uint32_t> failed{0};
    std::vector<std::thread> threads;
    for (int t = 0; t < 4; ++t) {
        threads.emplace_back([&, t] {
            for (int i = 0; i < 100; ++i) {
                if (t % 2) {
                    const auto pull = Pull::create({2, 48000}, 64, [](std::span<float> block) { for (float& x : block) x = 0.1f; });
                    if (!pull) { ++failed; continue; }
                    pull->start();
                    if (i % 10 == 0) std::this_thread::sleep_for(std::chrono::milliseconds(6));
                    if (i % 3) pull->stop();
                } else {
                    const auto push = Push::create({2, 32000});
                    if (!push) { ++failed; continue; }
                    push->push(std::vector<float>(2 * 3000, 0.1f));
                    if (i % 10 == 0) std::this_thread::sleep_for(std::chrono::milliseconds(6));
                }
            }
        });
    }
    for (std::thread& t : threads) t.join();
    set_silent(false);
    CHECK_EQ(failed.load(), 0u);
}

TEST_MAIN_BEGIN
RUN(push_and_play);
RUN(come_and_go);
TEST_MAIN_END
