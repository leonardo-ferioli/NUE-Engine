// A voice on the mixer of the process that never ends by itself. It gives frames as the mixer has them, so the mixer neither folds nor resamples what is folded and resampled here.
#pragma once
#include "stage/stage.hpp"

#include <cstdint>
#include <memory>

namespace nue::legacy::host_sound {

class Voice {
public:
    // Fill `frames` frames of the stage's channels at its rate. On the thread that asks the mixer, which is locked: no call to the mixer from here.
    using Render = void (*)(void* self, float* out, uint32_t frames);
    Voice() = default;
    ~Voice() { close(); }
    Voice(const Voice&) = delete;
    Voice& operator=(const Voice&) = delete;
    bool open(std::shared_ptr<Stage> stage, Render render, void* self, const char* name);            // false, with a line in the log: the mixer has no voice left
    void close();                                           // `render` is not running, and will not run again
    void settle() const;                                    // a `render` that ran when this was called has ended
private:
    std::shared_ptr<Stage> stage_;
    nue_voice_id id_ = 0;
    Render render_ = nullptr;
    void* self_ = nullptr;
};

}  // namespace nue::legacy::host_sound
