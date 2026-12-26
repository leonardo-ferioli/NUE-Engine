// The title as an application of the console: what the host program tells it (it goes to the background, the console wants its resources) and the window it draws in.
// These functions may be called from any thread, also from one that never ran the title's code; the title hears of them on the thread of its window.
#pragma once
#include <cstdint>

namespace nue::legacy::xone {

// The title is about to stop being on the screen, or to end: it saves its state. Waits until it says that it is ready, at most `milliseconds`; false when it did
// not. Called on the title's own window thread it does not wait for what other threads of the title must finish.
bool suspend_title(uint32_t milliseconds = 1000);
void resume_title();

enum class ResourceAvailability : int32_t { Full = 0, Constrained = 1 };       // Constrained: something else has the focus, and the title should use less
void set_resource_availability(ResourceAvailability now);

void set_window_visible(bool visible);                          // what the title starts with: visible, and active since it activates its window
void set_window_active(bool active);
void close_window();                                            // the title's loop of events ends, if it is one that waits for that
void* core_window();                                            // the title's CoreWindow, as an interface pointer; the reference is the layer's

}  // namespace nue::legacy::xone
