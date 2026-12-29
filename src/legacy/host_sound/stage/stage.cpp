#include "stage/stage.hpp"

#include "nue/core.h"
#include "nue_legacy/host_sound/output.hpp"

#include <mutex>

namespace nue::legacy::host_sound {
namespace {
struct Process {
    std::mutex mutex;
    std::weak_ptr<Stage> now;
    nue_mixer given = nullptr;
    bool silent = false;
};
Process& process() { static Process* p = new Process; return *p; }          // stays: a voice may outlive whatever else is static

bool read_spec(Stage& stage) {
    nue_audio_spec spec{};
    if (nue_mixer_get_spec(stage.mixer, &spec) < 0) return false;
    stage.channels = spec.channels;
    stage.rate = spec.sample_rate;
    return true;
}

std::shared_ptr<Stage> around(nue_mixer mixer) {
    auto stage = std::make_shared<Stage>();
    stage->mixer = mixer;
    if (read_spec(*stage)) return stage;
    NUE_LOGW("host_sound", "the mixer that set_mixer() was given is not there any more: this module makes its own");
    return nullptr;
}
}  // namespace

bool Stage::alive() const {
    nue_audio_spec spec{};
    return nue_mixer_get_spec(mixer, &spec) >= 0;
}

double Stage::delay() const {
    nue_audio_latency latency;
    NUE_STRUCT_INIT(&latency);
    const nue_audio_stream stream = nue_mixer_get_stream(mixer);
    if (!stream || nue_audio_stream_get_latency(stream, &latency) < 0) return clock;
    return double(latency.device_latency_ns) / 1e9;
}

double Stage::request() const {
    nue_audio_latency latency;
    NUE_STRUCT_INIT(&latency);
    const nue_audio_stream stream = nue_mixer_get_stream(mixer);
    if (!stream || nue_audio_stream_get_latency(stream, &latency) < 0) return clock;
    return double(latency.device_buffer_frames) / rate;
}

std::shared_ptr<Stage> open_stage() {
    std::shared_ptr<Stage> now, stage;                      // outlive the lock: whoever lets go of a stage last waits for its thread
    Process& p = process();
    std::lock_guard lock(p.mutex);
    if ((now = p.now.lock()) && now->alive()) return now;
    if (!p.silent) {
        if (p.given) stage = around(p.given);
        if (!stage) stage = open_device();
    }
    if (!stage) stage = open_clock();
    if (stage && !read_spec(*stage)) stage.reset();
    p.now = stage;
    return stage;
}

void set_silent(bool on) {
    Process& p = process();
    std::lock_guard lock(p.mutex);
    p.silent = on;
    p.now.reset();                                          // voices that play go on where they are
}

void set_mixer(void* nue_mixer_handle) {
    Process& p = process();
    std::lock_guard lock(p.mutex);
    p.given = static_cast<nue_mixer>(nue_mixer_handle);
    p.now.reset();
}

uint32_t output_channels() {
    std::shared_ptr<Stage> now;
    Process& p = process();
    std::lock_guard lock(p.mutex);
    if ((now = p.now.lock()) && now->alive()) return now->channels;
    if (p.silent) return 2;
    nue_audio_spec spec{};
    if (p.given && nue_mixer_get_spec(p.given, &spec) >= 0) return spec.channels;
    return device_channels();
}

}  // namespace nue::legacy::host_sound
