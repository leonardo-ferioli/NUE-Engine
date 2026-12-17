#include "nue_legacy/platform/virtual_gamepad.hpp"
#include <algorithm>
#include <chrono>
#include <cstring>

namespace nue::legacy::platform {

// ------------------------------------------------------------------------------------------------------------------------------------ the pad
void VirtualGamepad::set_connected(bool connected) { std::lock_guard lock(m_); connected_ = connected; }
void VirtualGamepad::set_axis(uint32_t index, int16_t value) { std::lock_guard lock(m_); if (index < 8) state_.axes[index] = value; }
void VirtualGamepad::set_button(uint32_t index, bool down) {
    std::lock_guard lock(m_);
    if (index >= 32) return;
    state_.buttons = down ? (state_.buttons | (1u << index)) : (state_.buttons & ~(1u << index));
}
void VirtualGamepad::set_hat(uint32_t index, uint8_t mask) { std::lock_guard lock(m_); if (index < 4) state_.hats[index] = mask & 0x0F; }
void VirtualGamepad::release_all() { std::lock_guard lock(m_); state_ = GamepadState{}; }
bool VirtualGamepad::connected() const { std::lock_guard lock(m_); return connected_; }
GamepadState VirtualGamepad::state() const { std::lock_guard lock(m_); return state_; }
GamepadInfo VirtualGamepad::info() const {
    GamepadInfo g;
    g.id = kId;
    { std::lock_guard lock(m_); g.name = name_; g.connected = connected_; }
    g.axes = 6; g.buttons = 32; g.hats = 1;
    g.xbox_style = true;
    return g;
}

// ------------------------------------------------------------------------------------------------------------------------------------ the decorator
VirtualPadInput::VirtualPadInput(Input& base, VirtualGamepad& pad, std::function<int64_t()> now) : base_(base), pad_(pad), now_(std::move(now)) {
    if (!now_) now_ = [] { return int64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count()); };
    forwarder_ = base_.add_listener([this](const InputEvent& event) { deliver(event); });
}

VirtualPadInput::~VirtualPadInput() { base_.remove_listener(forwarder_); }

void VirtualPadInput::deliver(const InputEvent& event) {
    std::vector<Listener> listeners;
    {
        std::lock_guard lock(m_);
        for (const auto& l : listeners_) listeners.push_back(l.second);
    }
    for (auto& l : listeners) l(event);
}

void VirtualPadInput::pump() {
    base_.pump();                                                   // its events reach `deliver` through the forwarder, in order
    const bool connected = pad_.connected();
    const GamepadState now = pad_.state();
    const int64_t time = now_();
    auto make = [&](InputEventKind kind, uint32_t code, int32_t value) {
        InputEvent e;
        e.kind = kind; e.time_ns = time; e.code = code; e.value = value; e.pad = VirtualGamepad::kId;
        return e;
    };
    std::vector<InputEvent> events;
    if (connected && !announced_) { announced_ = true; seen_ = GamepadState{}; events.push_back(make(InputEventKind::pad_added, 0, 0)); }
    if (!connected && announced_) { announced_ = false; events.push_back(make(InputEventKind::pad_removed, 0, 0)); }
    if (announced_) {
        for (uint32_t i = 0; i < 8; ++i) if (now.axes[i] != seen_.axes[i]) events.push_back(make(InputEventKind::pad_axis, i, now.axes[i]));
        for (uint32_t i = 0; i < 32; ++i) {
            const bool a = (now.buttons >> i) & 1, b = (seen_.buttons >> i) & 1;
            if (a != b) events.push_back(make(InputEventKind::pad_button, i, a ? 1 : 0));
        }
        for (uint32_t i = 0; i < 4; ++i) if (now.hats[i] != seen_.hats[i]) events.push_back(make(InputEventKind::pad_hat, i, now.hats[i]));
        seen_ = now;
    }
    for (const InputEvent& e : events) deliver(e);
}

std::vector<GamepadInfo> VirtualPadInput::gamepads() {
    std::vector<GamepadInfo> out = base_.gamepads();
    if (pad_.connected()) out.push_back(pad_.info());
    return out;
}

bool VirtualPadInput::gamepad_state(GamepadId id, GamepadState& out) {
    if (id != VirtualGamepad::kId) return base_.gamepad_state(id, out);
    if (!pad_.connected()) return false;
    out = pad_.state();
    return true;
}

uint32_t VirtualPadInput::add_listener(Listener listener) {
    std::lock_guard lock(m_);
    const uint32_t id = next_listener_++;
    listeners_.emplace_back(id, std::move(listener));
    return id;
}

void VirtualPadInput::remove_listener(uint32_t id) {
    std::lock_guard lock(m_);
    listeners_.erase(std::remove_if(listeners_.begin(), listeners_.end(), [id](const auto& p) { return p.first == id; }), listeners_.end());
}

}  // namespace nue::legacy::platform
