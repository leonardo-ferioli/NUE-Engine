// Windows only: keeps the system pointer hidden for as long as the application asked for it (nue_cursor_set_visible(false)).
//
// SDL_HideCursor alone is not enough on Windows. SDL answers WM_SETCURSOR with the cursor it believes is current, and SDL_RedrawCursor
// only gives "no cursor" while SDL has a mouse-focus window. When the pointer is moved by something SDL does not count as the mouse
// (a touch screen that reports itself as an HID mouse, a pen, a synthesized mouse event) SDL has no mouse focus, falls back to the
// default arrow and the arrow reappears over the window. The fix is to answer WM_SETCURSOR ourselves, in front of SDL's window
// procedure, while the application keeps the pointer hidden. Everything else (cursor kinds, show) still goes through SDL.
#include <SDL3/SDL.h>

#if defined(SDL_PLATFORM_WINDOWS)

#include <atomic>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <commctrl.h>

#include "cursor_win32.h"

namespace nue_sdl3_win32 {
namespace {

std::atomic<bool> g_hidden{false};
constexpr UINT_PTR kSubclassId = 0x4E554543u;   // 'NUEC'

LRESULT CALLBACK cursor_proc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam, UINT_PTR, DWORD_PTR) {
    if (msg == WM_SETCURSOR && LOWORD(lparam) == HTCLIENT && g_hidden.load(std::memory_order_relaxed)) {
        SetCursor(nullptr);
        return TRUE;   // handled: neither SDL nor DefWindowProc may put the arrow back
    }
    if (msg == WM_NCDESTROY) RemoveWindowSubclass(hwnd, cursor_proc, kSubclassId);
    return DefSubclassProc(hwnd, msg, wparam, lparam);
}

HWND hwnd_of(SDL_Window* win) {
    return win ? static_cast<HWND>(SDL_GetPointerProperty(SDL_GetWindowProperties(win), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr)) : nullptr;
}

// The window of this process under the pointer, if it is one of ours and the pointer is in its client area.
HWND our_window_under_pointer() {
    POINT pt;
    if (!GetCursorPos(&pt)) return nullptr;
    HWND h = WindowFromPoint(pt);
    if (!h || !GetWindowSubclass(h, cursor_proc, kSubclassId, nullptr)) return nullptr;
    return SendMessageW(h, WM_NCHITTEST, 0, MAKELPARAM(pt.x, pt.y)) == HTCLIENT ? h : nullptr;
}

}  // namespace

void attach_window(SDL_Window* win) {
    HWND h = hwnd_of(win);
    if (h) SetWindowSubclass(h, cursor_proc, kSubclassId, 0);
}

void detach_window(SDL_Window* win) {
    HWND h = hwnd_of(win);
    if (h) RemoveWindowSubclass(h, cursor_proc, kSubclassId);
}

void set_hidden(bool hidden) {
    g_hidden.store(hidden, std::memory_order_relaxed);
    // apply now: without a pointer move Windows would not ask for the cursor again
    if (HWND h = our_window_under_pointer()) SendMessageW(h, WM_SETCURSOR, reinterpret_cast<WPARAM>(h), MAKELPARAM(HTCLIENT, WM_MOUSEMOVE));
}

bool is_hidden() { return g_hidden.load(std::memory_order_relaxed); }

}  // namespace nue_sdl3_win32

#endif  // SDL_PLATFORM_WINDOWS
