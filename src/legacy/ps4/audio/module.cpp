// Puts the audio layer together (module.hpp).
#include "module.hpp"

#include "nue/core.h"

namespace nue::legacy::ps4 {
namespace audio {
namespace {
struct State { AudioConfig config; nue_mixer own = nullptr; };
State& state() { static auto* s = new State; return *s; }
}  // namespace

const AudioConfig& configuration() { return state().config; }
nue_mixer mixer() { State& s = state(); return s.config.silent ? nullptr : s.config.mixer ? s.config.mixer : s.own; }

static void open_mixer() {
    State& s = state();
    if (s.config.silent || s.config.mixer || s.own) return;
    nue_mixer_desc desc{};
    desc.struct_size = sizeof desc;
    desc.sample_rate = 48000;
    desc.channels = s.config.channels;
    desc.latency_ms = s.config.latency_ms;
    if (nue_mixer_create(&desc, &s.own) != NUE_OK) { s.own = nullptr; NUE_LOGW("ps4.audio", "this machine has no sound: the title plays to nobody"); return; }
    nue_mixer_start(s.own);
}
static void close_mixer() { State& s = state(); if (s.own) nue_mixer_destroy(s.own); s.own = nullptr; }

}  // namespace audio

void add_audio(const AudioConfig& config) {
    audio::state().config = config;
    audio::open_mixer();
    audio::add_out();
    audio::add_ajm();
    audio::add_ngs2();
    audio::add_audio3d();
    audio::offer_movie_sound();
}
void stop_audio() { audio::stop_out(); audio::close_mixer(); }

}  // namespace nue::legacy::ps4
