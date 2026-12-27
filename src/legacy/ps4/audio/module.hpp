// The parts of the audio layer and what they see of each other.
//
//   out/       libSceAudioOut, libSceAudioIn: ports, the pace of the title's audio thread        includes port.hpp
//   ajm/       libSceAjm: batches of codec jobs                                                  uses codec.hpp
//   codecs/    ATRAC9 (third_party/libatrac9), MP3 and AAC behind one interface                  codec.hpp
//   ngs2/      libSceNgs2: racks, voices, rendering into the title's grains                      uses codec.hpp and nue::audio
//   audio3d/   libSceAudio3d: objects, over a port                                               uses port.hpp
#pragma once
#include "nue_legacy/ps4/audio/audio.hpp"
#include "nue_legacy/ps4/bridge/errors.hpp"
#include "nue_legacy/ps4/bridge/library.hpp"
#include "nue_legacy/ps4/bridge/services.hpp"

namespace nue::legacy::ps4::audio {

const AudioConfig& configuration();
nue_mixer mixer();                        // the program's or the layer's; null when silent

void add_out();       void stop_out();    // out/exports.cpp
void add_ajm();                           // ajm/exports.cpp
void add_ngs2();                          // ngs2/exports.cpp
void add_audio3d();                       // audio3d/exports.cpp
void offer_movie_sound();                 // codecs/movie_sound.cpp: AAC for the movie player of the system layer, through the bridge

}  // namespace nue::legacy::ps4::audio
