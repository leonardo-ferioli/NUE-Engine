// Windows only (see cursor_win32.cpp): the pointer stays hidden until the application shows it again, whatever device moves it.
#pragma once

struct SDL_Window;

namespace nue_sdl3_win32 {
void attach_window(SDL_Window* win);    // subclass the window so WM_SETCURSOR honours the hidden state (window thread)
void detach_window(SDL_Window* win);
void set_hidden(bool hidden);           // remember the state and apply it at once if the pointer is over one of our windows
bool is_hidden();
}  // namespace nue_sdl3_win32
