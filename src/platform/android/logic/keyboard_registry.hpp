// Which attached input devices are real, physical, alphabetic keyboards (Bluetooth, USB OTG, docks).  SDL3 registers no
// keyboards on Android, so the platform layer counts them itself from InputManager's device list.  Pure logic.
#pragma once
#include <cstdint>
#include <vector>

namespace nue::android {

// A keyboard the user can type on: android.view.InputDevice.SOURCE_KEYBOARD, getKeyboardType() == KEYBOARD_TYPE_ALPHABETIC
// (2) and !isVirtual().  Everything else that announces SOURCE_KEYBOARD is not one: the on-screen keyboard (virtual),
// volume / power / headset-hook keys and many remote controls (non-alphabetic), and gamepads / joysticks that also report a
// keyboard source (they are gamepads, classify_sources() decides in their favour).  `enabled` is false for a device Android
// lists but that is switched off (InputDevice.isEnabled, API 29).
bool is_physical_alphabetic_keyboard(uint32_t sources, bool is_virtual, int keyboard_type, bool enabled = true);

struct KeyboardChange {
    enum class Kind { None, Added, Removed } kind = Kind::None;
    int32_t device_id = 0;
};

// Tracks the set of keyboard devices by Android device id.  Not thread safe: the owner serialises access.
class KeyboardRegistry {
public:
    // Feed every add / change / remove notification.  `exists` is false when the device is gone.  Returns the resulting
    // change of the keyboard set (None when the device is not a keyboard, or nothing changed: a "changed" notification for a
    // device that stays a keyboard is not a new keyboard).
    KeyboardChange update(int32_t device_id, bool exists, uint32_t sources, bool is_virtual, int keyboard_type,
                          bool enabled = true);
    bool contains(int32_t device_id) const;
    uint32_t count() const { return static_cast<uint32_t>(ids_.size()); }
    bool present() const { return !ids_.empty(); }
    // Ids in the order the keyboards were attached.
    const std::vector<int32_t>& ids() const { return ids_; }
    void clear() { ids_.clear(); }

private:
    std::vector<int32_t> ids_;
};

// Id space handed to the core: Android InputDevice ids are small positive ints (and -1 for virtual devices); SDL keyboard
// ids are SDL_KeyboardID values.  The tag keeps the two apart when the core merges both lists.
constexpr uint32_t kAndroidKeyboardIdTag = 0x40000000u;
inline uint32_t keyboard_nue_id(int32_t android_device_id) {
    return kAndroidKeyboardIdTag | (static_cast<uint32_t>(android_device_id) & 0x3FFFFFFFu);
}

} // namespace nue::android
