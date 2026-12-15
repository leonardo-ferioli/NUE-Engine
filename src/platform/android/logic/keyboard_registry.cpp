#include "keyboard_registry.hpp"

#include <algorithm>

#include "input_classify.hpp"

namespace nue::android {

bool is_physical_alphabetic_keyboard(uint32_t sources, bool is_virtual, int keyboard_type, bool enabled) {
    if (!enabled || is_virtual) return false;
    if (keyboard_type != 2) return false; // KEYBOARD_TYPE_ALPHABETIC; 0 none, 1 non-alphabetic (buttons, remotes)
    // classify_sources() puts gamepads / joysticks first, so a pad that also announces a keyboard source is not counted.
    return classify_sources(sources, is_virtual, keyboard_type) == InputKind::Keyboard;
}

bool KeyboardRegistry::contains(int32_t id) const { return std::find(ids_.begin(), ids_.end(), id) != ids_.end(); }

KeyboardChange KeyboardRegistry::update(int32_t id, bool exists, uint32_t sources, bool is_virtual, int keyboard_type,
                                        bool enabled) {
    KeyboardChange c;
    c.device_id = id;
    const bool is_kb = exists && is_physical_alphabetic_keyboard(sources, is_virtual, keyboard_type, enabled);
    auto it = std::find(ids_.begin(), ids_.end(), id);
    if (is_kb && it == ids_.end()) {
        ids_.push_back(id);
        c.kind = KeyboardChange::Kind::Added;
    } else if (!is_kb && it != ids_.end()) {
        ids_.erase(it);
        c.kind = KeyboardChange::Kind::Removed;
    }
    return c;
}

} // namespace nue::android
