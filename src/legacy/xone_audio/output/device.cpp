// A stream of nue_audio, which knows the machine's sound system and follows its default device.
#include "output/output.hpp"

#include "nue/audio.h"
#include "nue/core.h"

namespace nue::legacy::xone::audio {
namespace {
class Device final : public Output {
public:
    Device(Pull pull, void* user) : pull_(pull), user_(user) {}
    ~Device() override { if (stream_) nue_audio_stream_destroy(stream_); }
    bool open(OutputFormat format, uint32_t latency_ms) {
        nue_audio_stream_desc d{};
        d.struct_size = sizeof d;
        d.spec = {NUE_AUDIO_F32, format.channels, format.rate};
        d.flags = NUE_AUDIO_START_PAUSED | (latency_ms ? 0u : uint32_t(NUE_AUDIO_LOW_LATENCY));
        d.callback = [](void* self, void* out, uint32_t frames) { auto* d = static_cast<Device*>(self); d->pull_(d->user_, static_cast<float*>(out), frames); };
        d.userdata = this;
        d.latency_ms = latency_ms;
        return nue_audio_stream_create(&d, &stream_) >= 0;
    }
    bool start() override { return nue_audio_stream_start(stream_) >= 0; }
    void stop() override { nue_audio_stream_stop(stream_); }
    int64_t latency() const override {
        nue_audio_latency l{};
        l.struct_size = sizeof l;
        return nue_audio_stream_get_latency(stream_, &l) >= 0 ? int64_t(l.device_latency_ns / 100) : 0;
    }
private:
    const Pull pull_;
    void* const user_;
    nue_audio_stream stream_ = nullptr;
};
}  // namespace

std::unique_ptr<Output> open_device(OutputFormat format, uint32_t latency_ms, Output::Pull pull, void* user) {
    auto d = std::make_unique<Device>(pull, user);
    if (d->open(format, latency_ms)) return d;
    NUE_LOGW("xone", "no sound: %s", nue_get_last_error_message());
    return nullptr;
}

uint32_t device_channels() {
    nue_audio_device_info info{};
    info.struct_size = sizeof info;
    if (nue_audio_get_device_info(0, &info) < 0) return 2;
    return info.preferred.channels >= 8 ? 8 : info.preferred.channels >= 6 ? 6 : 2;
}

}  // namespace nue::legacy::xone::audio
