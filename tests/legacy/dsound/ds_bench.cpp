// nue_dsound_bench: what the DirectSound layer costs (thread CPU time). A tool (not in ctest: timings are not assertions). It renders one minute of audio for the
// scenarios a client produces, prints nanoseconds per output frame, the share of one core at real time and a hash of the mixed output (the hash must
// not change when the mixer is optimised: the output is meant to stay bit-exact), then times the calls a streaming client makes on every poll.
//   nue_dsound_bench [seconds of audio per scenario, default 60]
#include <cstdlib>
#include <ctime>
#include <functional>

#include "nue/audio_dsp.h"
#include "test_support.hpp"

using namespace nue::dsound;
using namespace nue::dsound::testing;
namespace dsx = nue::dsound;

namespace {

// CPU time of this thread, so that other programs running on the machine do not count (a loaded machine still costs something: shared caches and cores).
#if defined(_WIN32)
extern "C" {
__declspec(dllimport) void* __stdcall GetCurrentThread(void);
__declspec(dllimport) int __stdcall GetThreadTimes(void*, void*, void*, void*, void*);
}
double now_s() {
    uint64_t creation, exit, kernel, user;
    if (!GetThreadTimes(GetCurrentThread(), &creation, &exit, &kernel, &user)) return 0;
    return double(kernel + user) * 1e-7;
}
#else
double now_s() {
    timespec ts{};
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts);
    return double(ts.tv_sec) + double(ts.tv_nsec) * 1e-9;
}
#endif

uint64_t fnv(const float* x, size_t n, uint64_t h) {
    for (size_t i = 0; i < n; ++i) {
        const auto q = uint16_t(int16_t(std::lrintf(std::clamp(x[i], -1.0f, 1.0f) * 32767.0f)));
        h = (h ^ (q & 0xffu)) * 0x100000001b3ull;
        h = (h ^ (q >> 8)) * 0x100000001b3ull;
    }
    return h;
}

// Deterministic "music": a few tones per channel, different in every channel.
std::vector<uint8_t> program(uint32_t frames, uint16_t channels, uint32_t rate) {
    std::vector<int16_t> v(size_t(frames) * channels);
    for (uint32_t i = 0; i < frames; ++i)
        for (uint16_t c = 0; c < channels; ++c) {
            const double t = double(i) / rate;
            const double s = 0.30 * std::sin(2.0 * 3.14159265358979 * (220.0 + 55.0 * c) * t) + 0.15 * std::sin(2.0 * 3.14159265358979 * (1760.0 + 110.0 * c) * t);
            v[size_t(i) * channels + c] = int16_t(std::lrint(s * 32767.0));
        }
    return s16_bytes(v);
}

struct Scenario {
    const char* name;
    uint32_t out_channels;
    std::function<void(Device&)> setup;
};

dsx::BufferId ring(Device& d, uint32_t flags, uint32_t rate, uint16_t channels, uint32_t frames, uint32_t mask = 0) {
    dsx::BufferDesc sd;
    sd.flags = flags;
    sd.bytes = frames * channels * 2;
    sd.has_format = true;
    sd.format = pcm16(rate, channels);
    sd.format.channel_mask = mask;
    const auto r = d.create_buffer(sd);
    const auto data = program(frames, channels, rate);
    dsx::Regions reg;
    d.lock(r.id, 0, uint32_t(data.size()), 0, reg);
    d.unlock(r.id, reg, bytes_of(data, 0, reg.bytes1), bytes_of(data, reg.bytes1, reg.bytes2));
    return r.id;
}

void run(const Scenario& s, double seconds) {
    dsx::Config c;
    auto dev = dsx::make_device(c);
    dev->set_output({48000, s.out_channels, speaker::default_mask(s.out_channels)}, 480);
    s.setup(*dev);
    const uint32_t request = 480;   // 10 ms, as a device asks
    std::vector<float> out(size_t(request) * s.out_channels);
    const uint64_t total = uint64_t(seconds * 48000.0) / request * request;
    uint64_t h = 0xcbf29ce484222325ull;
    for (int i = 0; i < 20; ++i) dev->render(out.data(), request);   // warm up (resampler primed, gains settled)
    const double t0 = now_s();
    for (uint64_t done = 0; done < total; done += request) {
        dev->render(out.data(), request);
        h = fnv(out.data(), out.size(), h);
    }
    const double mix = now_s() - t0;
    // The hash is part of the loop above: measure it alone and take it out.
    const double t1 = now_s();
    uint64_t h2 = 0xcbf29ce484222325ull;
    for (uint64_t done = 0; done < total; done += request) h2 = fnv(out.data(), out.size(), h2);
    const double hash_cost = now_s() - t1;
    const double pure = std::max(mix - hash_cost, 1e-9);
    std::printf("%-44s %8.1f ns/frame  %6.3f %% of a core  hash %016llx\n", s.name, pure * 1e9 / double(total), 100.0 * pure / (double(total) / 48000.0),
                static_cast<unsigned long long>(h));
    (void)h2;
}

void bench_resampler(const char* name, nue_resample_quality q, double seconds) {
    nue_resampler r = nullptr;
    if (nue_resampler_create(2, 44100.0, 48000.0, q, &r) != NUE_OK) return;
    const auto bytes = program(44100, 2, 44100);
    std::vector<float> in(44100 * 2), out(48000 * 2 + 64);
    for (size_t i = 0; i < in.size(); ++i) {
        int16_t v;
        std::memcpy(&v, &bytes[i * 2], 2);
        in[i] = float(v) / 32768.0f;
    }
    uint64_t frames = 0;
    const double t0 = now_s();
    for (int sec = 0; sec < int(seconds); ++sec) {
        uint32_t used_total = 0;
        while (used_total < 44100) {
            uint32_t used = 0, made = 0;
            nue_resampler_process(r, in.data() + size_t(used_total) * 2, std::min<uint32_t>(240, 44100 - used_total), &used, out.data(), 48000, &made);
            used_total += used;
            frames += made;
            if (!used && !made) break;
        }
    }
    const double t = now_s() - t0;
    std::printf("%-44s %8.1f ns/frame  %6.3f %% of a core\n", name, t * 1e9 / double(frames), 100.0 * t / (double(frames) / 48000.0));
    nue_resampler_destroy(r);
}

void bench_calls() {
    dsx::Config c;
    auto dev = dsx::make_device(c);
    dev->set_output({48000, 2, speaker::stereo}, 480);
    const auto id = ring(*dev, 0x18000, 44100, 2, 22048);
    dev->play(id, 0, dsx::play_flag::looping);
    std::vector<float> out(480 * 2);
    dev->render(out.data(), 480);
    const std::vector<uint8_t> chunk(441 * 4, 0x11);   // 10 ms of the ring
    const int n = 2000000;
    uint32_t sink = 0;
    double t0 = now_s();
    for (int i = 0; i < n; ++i) {
        uint32_t st = 0;
        dev->get_status(id, st);
        sink += st;
    }
    const double status = (now_s() - t0) * 1e9 / n;
    t0 = now_s();
    for (int i = 0; i < n; ++i) {
        uint32_t p = 0;
        dev->get_current_position(id, &p, nullptr);
        sink += p;
    }
    const double position = (now_s() - t0) * 1e9 / n;
    t0 = now_s();
    for (int i = 0; i < n; ++i) {
        dsx::Regions r;
        dev->lock(id, uint32_t(i % 20000) * 4, uint32_t(chunk.size()), 0, r);
        dev->unlock(id, r, bytes_of(chunk, 0, r.bytes1), bytes_of(chunk, r.bytes1, r.bytes2));
    }
    const double lock = (now_s() - t0) * 1e9 / n;
    std::printf("calls: GetStatus %.1f ns, GetCurrentPosition %.1f ns, Lock+Unlock of 10 ms %.1f ns; one 10 ms poll (status, position, lock, unlock) %.1f ns  [%u]\n",
                status, position, lock, status + position + lock, sink & 1u);
}

}  // namespace

int main(int argc, char** argv) {
    const double seconds = argc > 1 ? std::atof(argv[1]) : 60.0;
    const std::vector<Scenario> scenarios = {
        {"no buffer playing", 2, [](Device&) {}},
        {"ring 44.1k stereo -> 48k stereo (the game)", 2, [](Device& d) { d.play(ring(d, 0x18000, 44100, 2, 22048), 0, 1); }},
        {"ring 48k stereo -> 48k stereo (same rate)", 2, [](Device& d) { d.play(ring(d, 0x18000, 48000, 2, 24000), 0, 1); }},
        {"ring 44.1k 5.1 -> 48k stereo (down-mix)", 2, [](Device& d) { d.play(ring(d, 0x18000, 44100, 6, 22048, 0x3F), 0, 1); }},
        {"ring 44.1k 5.1 -> 48k 5.1", 6, [](Device& d) { d.play(ring(d, 0x18000, 44100, 6, 22048, 0x3F), 0, 1); }},
        {"1 buffer 22.05k stereo, volume+pan", 2, [](Device& d) {
             const auto id = ring(d, dsx::buffer_flag::ctrl_volume | dsx::buffer_flag::ctrl_pan, 22050, 2, 11025);
             d.set_volume(id, -1800);
             d.set_pan(id, 300);
             d.play(id, 0, 1);
         }},
        {"32 buffers 22.05k stereo, volume+pan", 2, [](Device& d) {
             for (int i = 0; i < 32; ++i) {
                 const auto id = ring(d, dsx::buffer_flag::ctrl_volume | dsx::buffer_flag::ctrl_pan, 22050, 2, 11025 + uint32_t(i) * 16);
                 d.set_volume(id, -1800 - i * 20);
                 d.set_pan(id, (i - 16) * 300);
                 d.play(id, 0, 1);
             }
         }},
        {"32 buffers 48k mono, same rate", 2, [](Device& d) {
             for (int i = 0; i < 32; ++i) {
                 const auto id = ring(d, dsx::buffer_flag::ctrl_volume, 48000, 1, 24000 + uint32_t(i) * 16);
                 d.set_volume(id, -3000);
                 d.play(id, 0, 1);
             }
         }},
        {"16 3D buffers 22.05k mono (balance)", 2, [](Device& d) {
             for (int i = 0; i < 16; ++i) {
                 const auto id = ring(d, dsx::buffer_flag::ctrl_3d | dsx::buffer_flag::ctrl_volume, 22050, 1, 11025 + uint32_t(i) * 16);
                 dsx::Buffer3D b;
                 b.position = {float(i - 8), 0.0f, 4.0f};
                 d.set_buffer_3d(id, b);
                 d.set_volume(id, -2400);
                 d.play(id, 0, 1);
             }
         }},
    };
    for (const Scenario& s : scenarios) run(s, seconds);
    bench_resampler("nue_resampler alone, 44.1k -> 48k stereo MEDIUM", NUE_RESAMPLE_MEDIUM, std::min(seconds, 20.0));
    bench_resampler("nue_resampler alone, 44.1k -> 48k stereo FAST", NUE_RESAMPLE_FAST, std::min(seconds, 20.0));
    bench_calls();
    return 0;
}
