// The SDL3 side of NUE's own gamepad list (src/core/internal/known_pads.h): the mappings SDL lacks and the travel of the triggers. backend_sdl3.cpp tells it
// which pads are open; it knows nothing else of the backend. Every function may be called from any thread, except pump() (the thread that pumps events).
#pragma once
#include <SDL3/SDL.h>
#include <cstdint>

namespace nue_sdl3_pads {

void add_mappings();                                    // before SDL_Init, so that a pad that is already connected is announced as a gamepad
void opened(SDL_JoystickID id, SDL_Gamepad* pad);       // does nothing for a pad that is not in the list
void closed(SDL_JoystickID id);
void shutdown();                                        // before SDL_Quit

// Turns SDL's value of an axis (nue_gamepad_axis) into the one the application gets; other axes and other pads keep theirs. False: the value comes from the
// HID reports, so pump() announces its changes and SDL's own axis event must be dropped.
bool axis_value(SDL_JoystickID id, int nue_axis, int16_t* value);

void pump(bool active);                                 // reads the waiting HID reports, pushes the axis events; not active: the triggers rest

}  // namespace nue_sdl3_pads
