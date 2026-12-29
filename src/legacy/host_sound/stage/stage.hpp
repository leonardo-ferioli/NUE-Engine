// Where the voices of this module play: a mixer of NUE's, and whoever makes it go on: the machine's device, or a clock in its place. The process has one, made with the first voice
// and gone with the last; a mixer that the port gave stays the port's.
#pragma once
#include "nue/mixer.h"

#include <cstdint>
#include <memory>

namespace nue::legacy::host_sound {

struct Stage {
    virtual ~Stage() = default;
    nue_mixer mixer = nullptr;
    uint32_t channels = 2, rate = 48000;
    double delay() const;                                   // seconds from the mixer to the ear
    double request() const;                                 // seconds of sound that are asked for at once, as far as anybody knows
    double clock = 0;                                       // both of them where a clock asks
    bool alive() const;                                     // nue_shutdown() ends every mixer
};

std::shared_ptr<Stage> open_stage();                        // the one that is there, or a new one. Null: no memory for a mixer
std::shared_ptr<Stage> open_device();                       // null: this machine has none, and the log says why
std::shared_ptr<Stage> open_clock();
uint32_t device_channels();                                 // of the machine's own device, in a layout that NUE's mixer knows: 2, 6 or 8

}  // namespace nue::legacy::host_sound
