// What the parts of the module share.
#pragma once
#include "nue_legacy/xone_audio/audio.hpp"

#include <cstddef>

namespace nue::legacy::xone::audio {

const AudioConfig& settings();
uint32_t mix_channels();                                    // of the title's mix: 2, 6 or 8
void* task_copy(const void* data, size_t bytes);            // memory that the title frees with CoTaskMemFree

}  // namespace nue::legacy::xone::audio
