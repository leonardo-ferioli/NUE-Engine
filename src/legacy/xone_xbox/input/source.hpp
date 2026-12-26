// The gamepads of the machine, from NUE's input: what a controller of the console needs of them and nothing of the title.
#pragma once
#include "nue/input.h"

#include <functional>
#include <vector>

namespace nue::legacy::xone::xbox::input {

struct PadState {
    uint64_t timestamp = 0;                                 // 100 ns; changes when the state does
    uint32_t buttons = 0;                                   // bit i: nue_gamepad_button i
    float left_trigger = 0, right_trigger = 0;              // 0 to 1
    float left_x = 0, left_y = 0, right_x = 0, right_y = 0; // -1 to 1; up and right are positive. As the pad gives them: no dead zone
};
std::vector<nue_gamepad_id> connected_pads();
PadState read_pad(nue_gamepad_id id);                       // at rest when it is not there any more
void rumble(nue_gamepad_id id, float left, float right, float left_trigger, float right_trigger);        // 0 to 1; until the next call
// `changed` hears of a pad that comes (true) or goes, on NUE's thread of events: it must only take note.
void watch_pads(std::function<void(nue_gamepad_id, bool)> changed);

}  // namespace nue::legacy::xone::xbox::input
