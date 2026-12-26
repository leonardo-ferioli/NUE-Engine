#include "input/source.hpp"

#include "nue/app.h"
#include "nue/core.h"

#include <algorithm>

namespace nue::legacy::xone::xbox::input {

std::vector<nue_gamepad_id> connected_pads() {
    uint32_t count = 0;
    if (NUE_FAILED(nue_gamepad_list(nullptr, 0, &count)) || !count) return {};
    std::vector<nue_gamepad_id> ids(count);
    if (NUE_FAILED(nue_gamepad_list(ids.data(), count, &count))) return {};
    ids.resize(std::min<size_t>(ids.size(), count));
    return ids;
}

PadState read_pad(nue_gamepad_id id) {
    nue_gamepad_state s;
    NUE_STRUCT_INIT(&s);
    PadState p;
    if (NUE_FAILED(nue_gamepad_get_state(id, &s))) return p;
    const auto axis = [&](nue_gamepad_axis a) { return std::clamp(float(s.axes[a]) / 32767.0f, -1.0f, 1.0f); };
    p.timestamp = uint64_t(s.timestamp_ns) / 100;
    p.buttons = s.buttons;
    p.left_trigger = std::max(axis(NUE_PAD_AXIS_LEFT_TRIGGER), 0.0f);
    p.right_trigger = std::max(axis(NUE_PAD_AXIS_RIGHT_TRIGGER), 0.0f);
    p.left_x = axis(NUE_PAD_AXIS_LEFTX);
    p.left_y = -axis(NUE_PAD_AXIS_LEFTY);                   // NUE's up is negative
    p.right_x = axis(NUE_PAD_AXIS_RIGHTX);
    p.right_y = -axis(NUE_PAD_AXIS_RIGHTY);
    return p;
}

void rumble(nue_gamepad_id id, float left, float right, float left_trigger, float right_trigger) {
    constexpr uint32_t kLong = 10 * 60 * 1000;              // the console's motors go on until told otherwise; this bounds what a title forgets
    const auto level = [](float v) { return v > 0 ? uint16_t(std::min(v, 1.0f) * 65535.0f) : uint16_t(0); };             // also for a NaN
    const uint16_t low = level(left), high = level(right), lt = level(left_trigger), rt = level(right_trigger);
    nue_gamepad_rumble(id, low, high, low || high ? kLong : 0);
    nue_gamepad_info info;
    NUE_STRUCT_INIT(&info);
    if (NUE_SUCCEEDED(nue_gamepad_get_info(id, &info)) && info.caps & NUE_PADCAP_TRIGGER_RUMBLE) nue_gamepad_rumble_triggers(id, lt, rt, lt || rt ? kLong : 0);
}

void watch_pads(std::function<void(nue_gamepad_id, bool)> changed) {
    static std::function<void(nue_gamepad_id, bool)> told;
    const bool first = !told;
    told = std::move(changed);
    if (!first) return;
    const nue_result r = nue_event_add_watcher([](void*, const nue_event* e) -> nue_bool {
        if (e->type == NUE_EVENT_GAMEPAD_ADDED || e->type == NUE_EVENT_GAMEPAD_REMOVED) told(e->payload.gamepad.gamepad_id, e->type == NUE_EVENT_GAMEPAD_ADDED);
        return NUE_TRUE;
    }, nullptr);
    if (NUE_FAILED(r)) NUE_LOGW("xone", "NUE's events cannot be watched (%d): the title will not hear of controllers that come and go. add_xbox goes after nue_init", int(r));
}

}  // namespace nue::legacy::xone::xbox::input
