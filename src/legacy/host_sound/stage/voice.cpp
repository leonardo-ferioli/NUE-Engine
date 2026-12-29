#include "stage/voice.hpp"

#include "nue/core.h"

#include <utility>

namespace nue::legacy::host_sound {

bool Voice::open(std::shared_ptr<Stage> stage, Render render, void* self, const char* name) {
    stage_ = std::move(stage);
    render_ = render;
    self_ = self;
    nue_voice_desc d;
    NUE_STRUCT_INIT(&d);
    d.kind = NUE_VOICE_CALLBACK;
    d.flags = NUE_VOICE_START_PLAYING | NUE_VOICE_NO_PITCH;
    d.priority = INT32_MAX;                                 // a port's mixer that runs out of voices takes another one
    d.spec = {NUE_AUDIO_F32, stage_->channels, stage_->rate};
    d.pull = [](void* voice, void* out, uint32_t frames) -> uint32_t {
        auto* v = static_cast<Voice*>(voice);
        v->render_(v->self_, static_cast<float*>(out), frames);
        return frames;
    };
    d.userdata = this;
    d.debug_name = name;
    if (nue_voice_create(stage_->mixer, &d, &id_) >= 0) return true;
    id_ = 0;
    NUE_LOGE("host_sound", "no voice for %s: %s", name, nue_get_last_error_message());
    return false;
}

void Voice::close() {
    if (id_) nue_voice_destroy(stage_->mixer, id_);         // takes the lock that is held while a voice renders
    id_ = 0;
    stage_.reset();
}

void Voice::settle() const {
    nue_voice_state state;
    NUE_STRUCT_INIT(&state);
    if (id_) nue_voice_get_state(stage_->mixer, id_, &state);        // for the same lock
}

}  // namespace nue::legacy::host_sound
