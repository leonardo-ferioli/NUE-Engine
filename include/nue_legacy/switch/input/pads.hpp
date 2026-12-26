// Controllers, touch, motion and vibration of the Switch.
#pragma once
#include <array>
#include <cstdint>
#include <memory>
#include <vector>

namespace nue::legacy::nx {

class Host;

enum Button : uint64_t {
    kA = 1u << 0, kB = 1u << 1, kX = 1u << 2, kY = 1u << 3, kStickL = 1u << 4, kStickR = 1u << 5, kL = 1u << 6, kR = 1u << 7, kZL = 1u << 8, kZR = 1u << 9, kPlus = 1u << 10, kMinus = 1u << 11,
    kLeft = 1u << 12, kUp = 1u << 13, kRight = 1u << 14, kDown = 1u << 15,                  // 16 to 23: the sticks as buttons, which the layer adds
    kLeftSL = 1u << 24, kLeftSR = 1u << 25, kRightSL = 1u << 26, kRightSR = 1u << 27,
};
enum class Style : uint32_t { None = 0, Pro = 1, Handheld = 2, JoyPair = 4, JoyLeft = 8, JoyRight = 16 };                 // the console's bits
struct Motion { std::array<float, 3> acceleration{0, 0, -1}, rotation{}, angle{}; std::array<float, 9> direction{1, 0, 0, 0, 1, 0, 0, 0, 1}; };     // g; turns per second
struct PadState {
    Style style = Style::None;                  // None: nobody plays with it
    uint64_t buttons = 0;
    int32_t left_x = 0, left_y = 0, right_x = 0, right_y = 0;                               // -32767 to 32767, up and right positive
    Motion motion;
    uint8_t battery = 4;
};
struct Touch { uint32_t finger = 0, x = 0, y = 0, diameter_x = 0, diameter_y = 0, angle = 0; };                            // 1280 x 720
struct Vibration { float low_amplitude = 0, low_frequency = 160, high_amplitude = 0, high_frequency = 320; };

class InputSource {
public:
    virtual ~InputSource() = default;
    virtual PadState pad(uint32_t player) = 0;                                              // 0 to 7, and 8 for the console in the hands
    virtual std::vector<Touch> touches() = 0;
    virtual void vibrate(uint32_t player, bool right, const Vibration& v) = 0;
};
// Gamepads by player, keyboard for the first, mouse as a finger. `by_position`: the button at the right is A, whatever is printed on it; otherwise the one that says A.
std::unique_ptr<InputSource> create_input_source(bool by_position = true);

// nue_legacy_switch_input_guest: the service hid with its shared memory, and nn::hid by symbol. Before System::create(). The source is asked every 5 ms.
void add_input(Host& host, InputSource& source);

}  // namespace nue::legacy::nx
