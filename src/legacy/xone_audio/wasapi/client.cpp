// IAudioClient2: shared mode only, as on the console.
#include "wasapi/parts.hpp"
#include "wasapi/services.hpp"

#include <algorithm>

namespace nue::legacy::xone::audio {
namespace {
struct IAudioClient2;
constexpr uint32_t kEventCallback = 0x40000, kAutoConvert = 0x80000000, kDefaultQuality = 0x08000000;
constexpr uint32_t kKnownFlags = 0x10000 | 0x20000 | kEventCallback | 0x80000 | 0x100000 | 0x10000000 | 0x20000000 | 0x40000000 | kAutoConvert | kDefaultQuality;

using Bool32 = int32_t;
class Client final : public Object<Client, Interface<IAudioClient2>> {
public:
    Client() {
        using C = Client;
        vtable = vtable_named<Interface<IAudioClient2>, NUE_XONE_IUNKNOWN(C), &C::Initialize, &C::GetBufferSize, &C::GetStreamLatency, &C::GetCurrentPadding, &C::IsFormatSupported, &C::GetMixFormat,
            &C::GetDevicePeriod, &C::Start, &C::Stop, &C::Reset, &C::SetEventHandle, &C::GetService, &C::IsOffloadCapable, &C::SetClientProperties, &C::GetBufferSizeLimits>("IAudioClient2");
    }
    void* query(const Guid& iid) {
        static constexpr Guid kClient{0x1CB9AD4C, 0xDBFA, 0x4C32, {0xB1, 0x78, 0xC2, 0xF5, 0x68, 0xA7, 0x03, 0xB2}}, kClient2{0x726778CD, 0xF60A, 0x4EDA, {0x82, 0xDE, 0xE4, 0x76, 0x10, 0xCD, 0x78, 0xAA}};
        return iid == kIidUnknown || iid == kClient || iid == kClient2 ? guest() : nullptr;
    }

    HResult Initialize(uint32_t mode, uint32_t flags, int64_t duration, int64_t, const WaveFormat* format, const Guid*) {
        if (!format) return E_Pointer;
        if (mode > 1) return E_InvalidArg;
        if (stream()) return kAlreadyInitialized;
        if (mode == 1) return kExclusiveNotAllowed;
        if (flags & ~kKnownFlags) return kInvalidStreamFlag;
        if (duration < 0) return E_InvalidArg;
        Samples s;
        if (!parse(*format, s)) return format->tag == kPcm || format->tag == kFloat || format->tag == kExtensible ? E_InvalidArg : kUnsupportedFormat;
        if (s.rate != 48000 && !(flags & kAutoConvert)) return kUnsupportedFormat;
        // At least two periods; more is as asked, up to two seconds.
        const uint64_t asked = (uint64_t(std::min<int64_t>(duration, 20000000)) * s.rate + 9999999) / 10000000, least = 2ull * s.rate / 100;
        std::lock_guard lock(mutex_);
        if (stream_) return kAlreadyInitialized;
        stream_ = std::make_shared<Stream>(s, uint32_t(std::max(asked, least)), flags & kEventCallback);
        return S_Ok;
    }
    HResult GetBufferSize(uint32_t* out) { const auto s = stream(); if (!out) return E_Pointer; if (!s) return kNotInitialized; *out = s->capacity; return S_Ok; }
    HResult GetStreamLatency(int64_t* out) { const auto s = stream(); if (!out) return E_Pointer; if (!s) return kNotInitialized; *out = s->latency(); return S_Ok; }
    HResult GetCurrentPadding(uint32_t* out) { const auto s = stream(); if (!out) return E_Pointer; if (!s) return kNotInitialized; *out = s->padding(); return S_Ok; }
    HResult IsFormatSupported(uint32_t mode, const WaveFormat* format, void** closest) {
        if (!format || (mode == 0 && !closest)) return E_Pointer;
        if (closest) *closest = nullptr;
        if (mode) return kUnsupportedFormat;
        Samples s;
        if (!parse(*format, s)) return kUnsupportedFormat;
        if (s.rate == 48000) return S_Ok;
        *closest = task_mix_format();
        return *closest ? S_False : E_OutOfMemory;
    }
    HResult GetMixFormat(void** out) { if (!out) return E_Pointer; *out = task_mix_format(); return *out ? S_Ok : E_OutOfMemory; }
    HResult GetDevicePeriod(int64_t* usual, int64_t* least) {
        if (!usual && !least) return E_Pointer;
        if (usual) *usual = 100000;
        if (least) *least = 100000;
        return S_Ok;
    }
    HResult Start() { const auto s = stream(); return s ? s->start() : kNotInitialized; }
    HResult Stop() { const auto s = stream(); return s ? s->stop() : kNotInitialized; }
    HResult Reset() { const auto s = stream(); return s ? s->reset() : kNotInitialized; }
    HResult SetEventHandle(uint64_t handle) { const auto s = stream(); return s ? s->set_event(handle) : kNotInitialized; }
    HResult GetService(const Guid* iid, void** out) {
        if (!iid || !out) return E_Pointer;
        *out = nullptr;
        std::lock_guard lock(mutex_);
        if (!stream_) return kNotInitialized;
        return services_.get(*iid, stream_, out);
    }
    HResult IsOffloadCapable(int32_t, Bool32* out) { if (!out) return E_Pointer; *out = 0; return S_Ok; }
    HResult SetClientProperties(const void* properties) { if (!properties) return E_Pointer; return stream() ? kAlreadyInitialized : S_Ok; }
    HResult GetBufferSizeLimits(const WaveFormat*, Bool32, int64_t*, int64_t*) { return int32_t(0x88890022); }       // AUDCLNT_E_OFFLOAD_MODE_ONLY

private:
    std::shared_ptr<Stream> stream() const { std::lock_guard lock(mutex_); return stream_; }
    static void* task_mix_format() { const WaveFormatExtensible f = mix_format(mix_channels()); return task_copy(&f, sizeof f); }
    mutable std::mutex mutex_;
    std::shared_ptr<Stream> stream_;
    Services services_;                                     // one of each, as a title that asks twice expects
};
}  // namespace

HResult activate_client(const Guid& iid, void** out) {
    Client* c = make<Client>();
    const HResult r = c->QueryInterface(&iid, out);
    c->Release();
    return r;
}

}  // namespace nue::legacy::xone::audio
