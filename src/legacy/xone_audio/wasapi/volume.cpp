// ISimpleAudioVolume (the whole) and IAudioStreamVolume (each channel).
#include "wasapi/services.hpp"

namespace nue::legacy::xone::audio {
namespace {
struct ISimpleAudioVolume; struct IAudioStreamVolume;
bool good(float v) { return v >= 0.0f && v <= 1.0f; }

class SimpleVolume final : public Object<SimpleVolume, Interface<ISimpleAudioVolume>> {
public:
    static constexpr Guid kIids[] = {{0x87CE5498, 0x68D6, 0x44E5, {0x92, 0x15, 0x6D, 0xA4, 0x7E, 0xF8, 0x83, 0xD8}}};
    explicit SimpleVolume(std::shared_ptr<Stream> s) : stream_(std::move(s)) {
        using V = SimpleVolume;
        vtable = vtable_named<Interface<ISimpleAudioVolume>, NUE_XONE_IUNKNOWN(V), &V::SetMasterVolume, &V::GetMasterVolume, &V::SetMute, &V::GetMute>("ISimpleAudioVolume");
    }
    HResult SetMasterVolume(float v, const Guid*) { if (!good(v)) return E_InvalidArg; stream_->volume = v; return S_Ok; }
    HResult GetMasterVolume(float* out) { if (!out) return E_Pointer; *out = stream_->volume; return S_Ok; }
    HResult SetMute(int32_t on, const Guid*) { stream_->mute = on != 0; return S_Ok; }
    HResult GetMute(int32_t* out) { if (!out) return E_Pointer; *out = stream_->mute; return S_Ok; }
private:
    const std::shared_ptr<Stream> stream_;
};

class StreamVolume final : public Object<StreamVolume, Interface<IAudioStreamVolume>> {
public:
    static constexpr Guid kIids[] = {{0x93014887, 0x242D, 0x4068, {0x8A, 0x15, 0xCF, 0x5E, 0x93, 0xB9, 0x0F, 0xE3}}};
    explicit StreamVolume(std::shared_ptr<Stream> s) : stream_(std::move(s)) {
        using V = StreamVolume;
        vtable = vtable_named<Interface<IAudioStreamVolume>, NUE_XONE_IUNKNOWN(V), &V::GetChannelCount, &V::SetChannelVolume, &V::GetChannelVolume, &V::SetAllVolumes, &V::GetAllVolumes>("IAudioStreamVolume");
    }
    HResult GetChannelCount(uint32_t* out) { if (!out) return E_Pointer; *out = count(); return S_Ok; }
    HResult SetChannelVolume(uint32_t channel, float v) { if (channel >= count() || !good(v)) return E_InvalidArg; stream_->channel_volume[channel] = v; return S_Ok; }
    HResult GetChannelVolume(uint32_t channel, float* out) { if (!out) return E_Pointer; if (channel >= count()) return E_InvalidArg; *out = stream_->channel_volume[channel]; return S_Ok; }
    HResult SetAllVolumes(uint32_t n, const float* v) {
        if (!v) return E_Pointer;
        if (n != count()) return E_InvalidArg;
        for (uint32_t i = 0; i < n; ++i) if (!good(v[i])) return E_InvalidArg;
        for (uint32_t i = 0; i < n; ++i) stream_->channel_volume[i] = v[i];
        return S_Ok;
    }
    HResult GetAllVolumes(uint32_t n, float* out) {
        if (!out) return E_Pointer;
        if (n != count()) return E_InvalidArg;
        for (uint32_t i = 0; i < n; ++i) out[i] = stream_->channel_volume[i];
        return S_Ok;
    }
private:
    uint32_t count() const { return stream_->samples.channels; }
    const std::shared_ptr<Stream> stream_;
};
}  // namespace

void* make_volume(const Guid& iid, const std::shared_ptr<Stream>& s) {
    if (iid == SimpleVolume::kIids[0]) return make<SimpleVolume>(s)->guest();
    if (iid == StreamVolume::kIids[0]) return make<StreamVolume>(s)->guest();
    return nullptr;
}

}  // namespace nue::legacy::xone::audio
