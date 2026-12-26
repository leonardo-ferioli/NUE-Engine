// The part of this module that another package writes. The module's create() calls it after sndcore2 is there.
#pragma once
#include "nue_legacy/wiiu/audio/audio.hpp"

namespace nue::legacy::wiiu {

void add_snduser(Runtime& runtime, const AudioDesc& desc);       // snduser/    snduser2 and snd_user: MIX, AXFX, SP, AXART, SEQ, SYN

}  // namespace nue::legacy::wiiu
