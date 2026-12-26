// Through NUE to the device of this machine, with silence: it asks for samples at its rate, stops, starts again and closes. Skipped without a device.
#include "nue/core.h"
#include "nue_legacy/xone_audio/audio.hpp"
#include "nue_test.h"
#include "output/output.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <thread>
using namespace nue::legacy::xone::audio;

int main() {
    nue_init_desc d{};
    d.struct_size = sizeof d;
    d.subsystems = NUE_SUBSYSTEM_AUDIO;
    if (nue_init(&d) < 0) { std::printf("skipped: NUE does not start here\n"); return 77; }
    add_audio();
    {
        std::atomic<uint64_t> frames{0};
        auto device = open_device({2, 48000}, 0, [](void* user, float* out, uint32_t n) { std::fill(out, out + size_t(n) * 2, 0.0f); static_cast<std::atomic<uint64_t>*>(user)->fetch_add(n); }, &frames);
        if (!device) { std::printf("skipped: no device\n"); nue_shutdown(); return 77; }
        std::printf("the device takes %u channels, latency %.1f ms\n", device_channels(), double(device->latency()) / 10000);
        for (int round = 0; round < 3; ++round) {
            CHECK(device->start());
            const uint64_t from = frames;
            const auto start = std::chrono::steady_clock::now();
            while (frames - from < 24000 && std::chrono::steady_clock::now() - start < std::chrono::seconds(5)) std::this_thread::sleep_for(std::chrono::milliseconds(5));
            const double rate = double(frames - from) / std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
            std::printf("  %.0f frames a second\n", rate);
            CHECK(rate > 30000 && rate < 80000);            // the first blocks come at once
            device->stop();
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
            const uint64_t still = frames;
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            CHECK_EQ(frames.load(), still);
        }
    }
    nue_shutdown();
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() != 0;
}
