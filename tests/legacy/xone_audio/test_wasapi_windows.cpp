// The sound's objects against the ones of this Windows: what each call answers, in order and out of it. Both play only silence.
// Skipped where Windows has no device. What depends on the machine (channels, period) is not compared.
#include "dll.hpp"
#include "nue_legacy/xone_audio/audio.hpp"
#include "wasapi/format.hpp"

#include <algorithm>
using namespace both;
using nue::legacy::xone::audio::WaveFormat;
using nue::legacy::xone::audio::WaveFormatExtensible;

namespace {
constexpr Guid kEnumeratorClass{0xBCDE0395, 0xE52F, 0x467C, {0x8E, 0x3D, 0xC4, 0x57, 0x92, 0x91, 0x69, 0x2E}}, kEnumerator{0xA95664D2, 0x9614, 0x4F35, {0xA7, 0x46, 0xDE, 0x8D, 0xB6, 0x36, 0x17, 0xE6}},
    kDevice{0xD666063F, 0x1587, 0x4E43, {0x81, 0xF1, 0xB9, 0x48, 0xE8, 0x07, 0x36, 0x3F}}, kEndpoint{0x1BE09788, 0x6894, 0x4089, {0x85, 0x86, 0x9A, 0x2A, 0x6C, 0x26, 0x5A, 0xC5}},
    kClient{0x1CB9AD4C, 0xDBFA, 0x4C32, {0xB1, 0x78, 0xC2, 0xF5, 0x68, 0xA7, 0x03, 0xB2}}, kClient2{0x726778CD, 0xF60A, 0x4EDA, {0x82, 0xDE, 0xE4, 0x76, 0x10, 0xCD, 0x78, 0xAA}},
    kRender{0xF294ACFC, 0x3146, 0x4483, {0xA7, 0xBF, 0xAD, 0xDC, 0xA7, 0xC2, 0x60, 0xE2}}, kCapture{0xC8ADBD64, 0xE71E, 0x48A0, {0xA4, 0xDE, 0x18, 0x5C, 0x39, 0x5C, 0xD3, 0x17}},
    kClock{0xCD63314F, 0x3FBA, 0x4A1B, {0x81, 0x2C, 0xEF, 0x96, 0x35, 0x87, 0x28, 0xE7}}, kSimple{0x87CE5498, 0x68D6, 0x44E5, {0x92, 0x15, 0x6D, 0xA4, 0x7E, 0xF8, 0x83, 0xD8}},
    kStreamVolume{0x93014887, 0x242D, 0x4068, {0x8A, 0x15, 0xCF, 0x5E, 0x93, 0xB9, 0x0F, 0xE3}}, kNothing{0x12345678, 1, 2, {3}};

// The methods of an object, by their place in the table.
struct OurSound : Ours, Layer {
    static constexpr bool kReal = false;
    template <class R = HResult, class... A> static R at(void* object, unsigned slot, A... a) { return call_method<R>(current(), object, slot, a...); }
};
#if defined(_WIN32)
struct TheirSound : Theirs, Real {
    static constexpr bool kReal = true;
    template <class R = HResult, class... A> static R at(void* object, unsigned slot, A... a) { return (*static_cast<R (***)(void*, A...)>(object))[slot](object, a...); }
};
#else
struct TheirSound;
#endif
#define COMPARE_SOUND(name) if (argc < 2 || !std::strcmp(argv[1], #name)) compare<OurSound, TheirSound>(#name, []<class S>(Log& log) { name<S>(log); })

template <class S> void* enumerator() {
    void* e = nullptr;
    S::template call<HResult>("CoCreateInstance", &kEnumeratorClass, nullptr, 23, &kEnumerator, &e);
    return e;
}
template <class S> void* device() {
    void *e = enumerator<S>(), *d = nullptr;
    S::at(e, 4, 0, 0, &d);
    S::template at<uint32_t>(e, 2);
    return d;
}
template <class S> struct Client {
    void *device = ::device<S>(), *p = nullptr;
    WaveFormatExtensible* mix = nullptr;
    Client() { S::at(device, 3, &kClient2, 23u, nullptr, &p); S::at(p, 8, &mix); }
    ~Client() { S::template at<uint32_t>(p, 2); S::template at<uint32_t>(device, 2); S::template call<void>("CoTaskMemFree", mix); }
    HResult start(uint32_t flags, int64_t duration, const void* format = nullptr, int64_t period = 0, uint32_t mode = 0) { return S::at(p, 3, mode, flags, duration, period, format ? format : mix, nullptr); }
    template <class... A> HResult operator()(unsigned slot, A... a) { return S::at(p, slot, a...); }
};
enum : unsigned { kGetBufferSize = 4, kGetStreamLatency, kGetCurrentPadding, kIsFormatSupported, kGetMixFormat, kGetDevicePeriod, kStart, kStop, kReset, kSetEventHandle, kGetService, kIsOffloadCapable, kSetClientProperties };
constexpr uint32_t kEvent = 0x40000, kConvert = 0x80000000;
}  // namespace

template <class S> void devices(Log& log) {
    void *e = enumerator<S>(), *d = nullptr, *o = nullptr, *list = nullptr;
    Line{log, "default %x %d", S::at(e, 4, 0, 0, &d), d != nullptr};
    Line{log, "refused: %x %x %x", S::at(e, 4, 9, 0, &o), S::at(e, 4, 0, 9, &o), S::at(e, 4, 0, 0, nullptr)};
    char16_t* id = nullptr;
    uint32_t v = 0;
    Line{log, "id %x %d", S::at(d, 5, &id), id && id[0]};
    Line{log, "same %x, unknown %x, null %x", S::at(e, 5, id, &o), S::at(e, 5, u"nothing", &list), S::at(e, 5, nullptr, &list)};
    Line{log, "state %x %u", S::at(d, 6, &v), v};
    S::template call<void>("CoTaskMemFree", id);
    S::template at<uint32_t>(o, 2);
    Line{log, "endpoint %x", S::at(d, 0, &kEndpoint, &o)};
    Line{log, "flow %x %u", S::at(o, 3, &v), v};
    void* back = nullptr;
    Line{log, "and back %x %d", S::at(o, 0, &kDevice, &back), back == d};
    Line{log, "list %x %x %x", S::at(e, 3, 0, 1u, &list), S::at(e, 3, 0, 0u, &o), S::at(e, 3, 0, 16u, &o)};
    Line{log, "count %x %d", S::at(list, 3, &v), v > 0};
    Line{log, "item %x, too far %x", S::at(list, 4, 0u, &o), S::at(list, 4, 99u, &o)};
    Line{log, "callbacks %x %x", S::at(e, 6, nullptr), S::at(e, 7, nullptr)};
    Line{log, "activate %x %x", S::at(d, 3, &kNothing, 23u, nullptr, &o), S::at(d, 3, &kClient, 23u, nullptr, &o)};
    Line{log, "both are one %x %x", S::at(o, 0, &kClient2, &back), S::at(o, 0, &kDevice, &list)};
}

template <class S> void before(Log& log) {                  // Initialize
    Client<S> c;
    uint32_t v = 7;
    int64_t t = 0;
    void* s = nullptr;
    Line{log, "size %x latency %x padding %x", c(kGetBufferSize, &v), c(kGetStreamLatency, &t), c(kGetCurrentPadding, &v)};
    Line{log, "start %x stop %x reset %x event %x service %x", c(kStart), c(kStop), c(kReset), c(kSetEventHandle, uint64_t(4)), c(kGetService, &kRender, &s)};
    Line{log, "nulls %x %x %x %x", c(kGetBufferSize, nullptr), c(kGetMixFormat, nullptr), c(kGetDevicePeriod, nullptr, nullptr), c(kSetClientProperties, nullptr)};
    Line{log, "mix: %x, %u bits of %u, align %d, extra %u, float %u, rate %u", c.mix->basic.tag, c.mix->valid_bits, c.mix->basic.bits, c.mix->basic.align == c.mix->basic.channels * 4, c.mix->basic.extra, c.mix->kind.a,
        c.mix->basic.rate == 48000};
    WaveFormat pcm{1, 2, 44100, 44100 * 4, 4, 16, 0};
    void* closest = &pcm;
    Line{log, "supported %x %d", c(kIsFormatSupported, 0, c.mix, &closest), closest == nullptr};
    Line{log, "other rate %x", c(kIsFormatSupported, 0, &pcm, &closest)};
    Line{log, "null %x %x, mode %x", c(kIsFormatSupported, 0, c.mix, nullptr), c(kIsFormatSupported, 0, nullptr, &closest), c(kIsFormatSupported, 5, c.mix, &closest)};
    int32_t yes = 3;
    Line{log, "offload %x", c(kIsOffloadCapable, 0, &yes)};
    struct { uint32_t size = 16; int32_t offload = 0, category = 0, options = 0; } properties;
    Line{log, "properties %x", c(kSetClientProperties, &properties)};
    Line{log, "initialize %x", c.start(kEvent, 200000)};
    Line{log, "properties %x", c(kSetClientProperties, &properties)};
}

template <class S> void initialize(Log& log) {
    const auto one = [&](const char* what, uint32_t flags, int64_t duration, const void* format = nullptr, uint32_t mode = 0) { Client<S> c; log("%s: %x", what, c.start(flags, duration, format, 0, mode)); };
    one("plain", 0, 200000); one("event", kEvent, 200000); one("nothing", 0, 0); one("mode 7", 0, 200000, nullptr, 7); one("flag 1", 1, 200000);
    const WaveFormat pcm44{1, 2, 44100, 44100 * 4, 4, 16, 0}, bad{1, 2, 48000, 1, 1, 13, 0};
    one("44100", 0, 200000, &pcm44); one("44100 converted", kConvert, 200000, &pcm44); one("nonsense", 0, 200000, &bad);
    Client<S> c;
    Line{log, "null %x", S::at(c.p, 3, 0, 0u, int64_t(200000), int64_t(0), nullptr, nullptr)};
    Line{log, "first %x, again %x", c.start(0, 200000), c.start(0, 200000)};
    for (const int64_t t : {300000, 400000, 1000000, 5000000, 20000000}) {
        Client<S> d;
        uint32_t frames = 0;
        d.start(kEvent, t);
        Line{log, "%d ms: %x, %u frames", int(t / 10000), d(kGetBufferSize, &frames), frames};
    }
}

template <class S> void buffers(Log& log) {
    Client<S> c;
    c.start(0, 1000000);
    void *r = nullptr, *same = nullptr, *o = nullptr;
    uint8_t* data = nullptr;
    uint32_t n = 0, v = 9;
    Line{log, "service %x, again %x %d", c(kGetService, &kRender, &r), c(kGetService, &kRender, &same), r == same};
    Line{log, "others %x %x %x", c(kGetService, &kCapture, &o), c(kGetService, &kNothing, &o), c(kGetService, &kClient, &o)};
    c(kGetBufferSize, &n);
    Line{log, "none %x, too many %x", S::at(r, 3, 0u, &data), S::at(r, 3, n + 1, &data)};
    Line{log, "release without %x, nothing %x", S::at(r, 4, 1u, 0u), S::at(r, 4, 0u, 0u)};
    Line{log, "all %x %d, twice %x", S::at(r, 3, n, &data), data != nullptr, S::at(r, 3, 1u, &same)};
    Line{log, "release too many %x, right %x", S::at(r, 4, n + 1, 2u), S::at(r, 4, n, 2u)};
    Line{log, "padding %x %d, full %x", c(kGetCurrentPadding, &v), v == n, S::at(r, 3, 1u, &data)};
    Line{log, "reset %x, padding %x %u", c(kReset), c(kGetCurrentPadding, &v), v};
    Line{log, "less than asked %x %x", S::at(r, 3, 1000u, &data), S::at(r, 4, 600u, 2u)};
    Line{log, "padding %x %u", c(kGetCurrentPadding, &v), v};
    Line{log, "given back %x %x", S::at(r, 3, 100u, &data), S::at(r, 4, 0u, 0u)};
    Line{log, "padding %x %u", c(kGetCurrentPadding, &v), v};
    S::at(r, 3, 100u, &data);
    Line{log, "reset with a buffer out %x", c(kReset)};
    S::at(r, 4, 0u, 0u);
}

template <class S> void playing(Log& log) {
    Client<S> c;
    c.start(kEvent, 400000);
    void *r = nullptr, *clock = nullptr;
    uint8_t* data = nullptr;
    uint32_t n = 0, v = 0;
    c(kGetService, &kRender, &r);
    c(kGetService, &kClock, &clock);
    c(kGetBufferSize, &n);
    const uint64_t e = S::CreateEventW(nullptr, 0, 0, nullptr);
    Line{log, "start %x, event 0 %x, event %x, again %x", c(kStart), c(kSetEventHandle, uint64_t(0)), c(kSetEventHandle, e), c(kSetEventHandle, e)};
    S::at(r, 3, n, &data); S::at(r, 4, n, 2u);
    Line{log, "start %x, again %x, reset %x, stopped event %x", c(kStart), c(kStart), c(kReset), c(kSetEventHandle, e)};
    uint64_t frequency = 0, last = 0, written = n;
    S::at(clock, 3, &frequency);
    log("frequency %d", frequency == uint64_t(c.mix->basic.rate) * c.mix->basic.align);
    int events = 0, forward = 1, within = 1, taken = 0;
    for (int i = 0; i < 25; ++i) {
        events += uint32_t(S::WaitForSingleObject(e, 500)) == 0;
        uint64_t at = 0, when = 0;
        S::at(clock, 4, &at, &when);
        forward &= at >= last;
        within &= at / c.mix->basic.align <= written;
        last = at;
        c(kGetCurrentPadding, &v);
        if (v < n) { S::at(r, 3, n - v, &data); S::at(r, 4, n - v, 2u); written += n - v; ++taken; }
    }
    log("events %d, forward %d, within %d, refilled %d, moved %d", events, forward, within, taken > 10, last > 0);
    S::Sleep(150);                                          // it runs dry
    uint64_t at = 0;
    S::at(clock, 4, &at, nullptr);
    Line{log, "all heard %d, padding %x %u", at / c.mix->basic.align == written, c(kGetCurrentPadding, &v), v};
    log("still tells %d", uint32_t(S::WaitForSingleObject(e, 500)) == 0);
    Line{log, "stop %x, again %x", c(kStop), c(kStop)};
    Line{log, "reset %x", c(kReset)};
    S::at(clock, 4, &at, nullptr);
    Line{log, "from the start %d; again %x %x", int(at), c(kStart), c(kStop)};
    Client<S> plain;
    plain.start(0, 400000);
    Line{log, "no event: %x, start %x", plain(kSetEventHandle, e), plain(kStart)};
}

template <class S> void volumes(Log& log) {
    Client<S> c;
    c.start(0, 400000);
    void *whole = nullptr, *each = nullptr;
    Line{log, "services %x %x", c(kGetService, &kSimple, &whole), c(kGetService, &kStreamVolume, &each)};
    uint32_t n = 0;
    float v = 0;
    Line{log, "channels %x %d", S::at(each, 3, &n), n == c.mix->basic.channels};
    Line{log, "set %x, too much %x, too far %x", S::at(each, 4, 0u, 0.25f), S::at(each, 4, 0u, 1.5f), S::at(each, 4, 99u, 0.5f)};
    Line{log, "get %x %g", S::at(each, 5, 0u, &v), v};
    float all[8] = {0.5f, 0.75f, 1, 1, 1, 1, 1, 1};
    Line{log, "all %x, other count %x", S::at(each, 6, n, all), S::at(each, 6, n + 1, all)};
    float back[8] = {};
    Line{log, "back %x %g %g", S::at(each, 7, n, back), back[0], back[1]};
    int32_t mute = 5;
    Line{log, "whole %x, mute %x", S::at(whole, 4, &v), S::at(whole, 6, &mute)};
}

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    configure({});
    nue::legacy::xone::audio::add_audio({.silent = true});
    if (!open_library("combase.dll")) return 77;
#if defined(_WIN32)
    TheirSound::call<HResult>("CoInitializeEx", nullptr, 0);
    if (!device<TheirSound>()) { std::printf("skipped: this Windows has no sound device\n"); return 77; }
#endif
    COMPARE_SOUND(devices);
    COMPARE_SOUND(before);
    COMPARE_SOUND(initialize);
    COMPARE_SOUND(buffers);
    COMPARE_SOUND(playing);
    COMPARE_SOUND(volumes);
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() != 0;
}
