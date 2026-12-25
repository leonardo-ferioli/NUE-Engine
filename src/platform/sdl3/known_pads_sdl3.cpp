// See known_pads_sdl3.h.
#include "known_pads_sdl3.h"

#include "internal/core_internal.h"
#include "internal/known_pads.h"

#include <algorithm>
#include <cstring>
#include <map>
#include <mutex>
#include <vector>

namespace nue_sdl3_pads {
namespace {

// An open pad of the list. Where SDL gives its triggers as buttons (Windows), their travel is read from its HID reports: `dev` is set then.
struct Pad {
    const nuei::KnownPad* known = nullptr;
    SDL_hid_device* dev = nullptr;
    uint8_t raw[2] = {};                      // left, right: the last report
    int16_t axes[2] = {};                     // what the application has been told
};

std::mutex g_mutex;                           // taken after the backend's own mutex, never the other way round
std::map<SDL_JoystickID, Pad> g_pads;

}  // namespace

void add_mappings() {
    for (const nuei::KnownPad& p : nuei::kKnownXboxPads)
        if (p.mapping && SDL_AddGamepadMapping(p.mapping) < 0)
            NUE_LOGW("sdl3", "built-in mapping of pad %04x:%04x rejected: %s", p.vendor_id, p.product_id, SDL_GetError());
}

void opened(SDL_JoystickID id, SDL_Gamepad* pad) {
    Pad p;
    p.known = nuei::find_known_xbox_pad(SDL_GetGamepadVendor(pad), SDL_GetGamepadProduct(pad));
    if (!p.known) return;
    const char* path = SDL_GetGamepadPath(pad);
    if (p.known->right_trigger_byte && path) {
        p.dev = SDL_hid_open_path(path);
        if (!p.dev || SDL_hid_set_nonblocking(p.dev, 1) < 0) {
            NUE_LOGW("sdl3", "gamepad %u: no access to its HID reports (%s); its triggers are on/off", unsigned(id), SDL_GetError());
            if (p.dev) SDL_hid_close(p.dev);
            p.dev = nullptr;
        }
    }
    std::lock_guard<std::mutex> lock(g_mutex);
    g_pads[id] = p;
}

void closed(SDL_JoystickID id) {
    std::lock_guard<std::mutex> lock(g_mutex);
    auto it = g_pads.find(id);
    if (it == g_pads.end()) return;
    if (it->second.dev) SDL_hid_close(it->second.dev);
    g_pads.erase(it);
}

void shutdown() {
    std::lock_guard<std::mutex> lock(g_mutex);
    for (auto& kv : g_pads) if (kv.second.dev) SDL_hid_close(kv.second.dev);
    g_pads.clear();
}

bool axis_value(SDL_JoystickID id, int nue_axis, int16_t* value) {
    if (nue_axis != NUE_PAD_AXIS_LEFT_TRIGGER && nue_axis != NUE_PAD_AXIS_RIGHT_TRIGGER) return true;
    std::lock_guard<std::mutex> lock(g_mutex);
    auto it = g_pads.find(id);
    if (it == g_pads.end()) return true;
    const Pad& p = it->second;
    *value = p.dev ? p.axes[nue_axis == NUE_PAD_AXIS_RIGHT_TRIGGER] : nuei::trigger_axis_from_axis(*value, p.known->trigger_full);
    return !p.dev;
}

void pump(bool active) {
    struct Change { SDL_JoystickID id; int axis; int16_t value; };
    std::vector<Change> changes;              // pushed without the lock: a listener may ask for the state of the pad
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        for (auto& [id, p] : g_pads) {
            if (!p.dev) continue;
            unsigned char report[64];
            int n = 0;
            for (int i = 0; i < 128 && (n = SDL_hid_read(p.dev, report, sizeof(report))) > 0; ++i) {
                if (report[0] != p.known->report_id || n <= std::max(p.known->left_trigger_byte, p.known->right_trigger_byte)) continue;
                p.raw[0] = report[p.known->left_trigger_byte];
                p.raw[1] = report[p.known->right_trigger_byte];
            }
            if (n < 0) p.raw[0] = p.raw[1] = 0;   // the pad is gone: let go of the triggers, SDL's removal event follows
            for (int k = 0; k < 2; ++k) {
                const int16_t v = active ? nuei::trigger_axis(p.raw[k], p.known->trigger_full) : int16_t(0);
                if (v == p.axes[k]) continue;
                p.axes[k] = v;
                changes.push_back({id, k ? NUE_PAD_AXIS_RIGHT_TRIGGER : NUE_PAD_AXIS_LEFT_TRIGGER, v});
            }
            if (n < 0) { SDL_hid_close(p.dev); p.dev = nullptr; }
        }
    }
    for (const Change& c : changes) {
        nue_event e;
        std::memset(&e, 0, sizeof(e));
        e.type = NUE_EVENT_GAMEPAD_AXIS;
        e.payload.gamepad.gamepad_id = uint32_t(c.id);
        e.payload.gamepad.control = c.axis;
        e.payload.gamepad.value = c.value;
        nue_internal_push_event(&e);
    }
}

}  // namespace nue_sdl3_pads
