// AX, the sound of Wii U: libraries sndcore2 (snd_core) and snduser2 (snd_user). The mixer (ax.hpp) knows no guest and is tested alone.
#pragma once
#include "nue_legacy/wiiu/audio/ax.hpp"
#include "nue_legacy/wiiu/bridge/runtime.hpp"

#include <memory>

namespace nue::legacy::wiiu {

struct AudioDesc { ax::Sink* sink = nullptr; /* null: NUE's mixer */ float gamepad_level = 0; /* how much of the GamePad's sound goes into the output */ };
class Audio {
public:
    static std::unique_ptr<Audio> create(Runtime& runtime, const AudioDesc& desc);
    virtual ~Audio() = default;
};

}  // namespace nue::legacy::wiiu
