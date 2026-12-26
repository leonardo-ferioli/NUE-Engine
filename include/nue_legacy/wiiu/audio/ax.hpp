// The console's mixer: 96 voices of DSP ADPCM, PCM16 or PCM8, resampled and mixed every 3 ms into three devices (TV with 6 channels, GamePad with 4, the controllers'
// speakers with 1), each with a main bus and three auxiliary ones.
#pragma once
#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <vector>

namespace nue::legacy::wiiu::ax {

inline constexpr uint32_t kVoices = 96, kOutputRate = 48000;
enum class Format : uint16_t { Adpcm = 0, Pcm16 = 10, Pcm8 = 25 };
struct Ramp { uint16_t volume = 0; int16_t delta = 0; };         // 0x8000 is 1.0; delta a sample
struct Voice {
    bool playing = false, loop = false;
    Format format = Format::Pcm16;
    const uint8_t* data = nullptr;                               // big-endian samples; offsets count samples, or nibbles for ADPCM
    uint32_t loop_offset = 0, end_offset = 0, current = 0, loops = 0;
    std::array<int16_t, 16> coefficients{};
    uint16_t predictor_scale = 0, loop_predictor_scale = 0;
    std::array<int16_t, 2> history{}, loop_history{};
    uint32_t resampler = 1;                                      // 0 none, 1 linear, 2-4 with a low pass
    uint32_t ratio = 0x10000, fraction = 0;                      // 16.16 input samples for each output sample
    std::array<int16_t, 4> last{};
    Ramp envelope{0x8000, 0};
    std::array<std::array<std::array<Ramp, 4>, 6>, 4> mix{};     // [device: TV, GamePad 0, GamePad 1, controller][channel][bus]
    uint32_t delay = 0;                                          // samples before it starts
};
struct Bus { std::vector<int32_t> samples; };                    // one channel of one bus for one frame
class Mixer {
public:
    explicit Mixer(uint32_t rate);                               // 32000 or 48000
    std::array<Voice, kVoices> voices;
    uint32_t samples() const { return rate_ * 3 / 1000; }        // 96 or 144
    struct Hooks {                                               // called while a frame is made, in the console's order
        std::function<void(uint32_t device, uint32_t bus, std::span<std::vector<int32_t>> channels)> aux;
        std::function<void(uint32_t device, std::span<std::vector<int32_t>> channels)> final_mix;       // at 48,000 Hz
        std::function<void(uint32_t voice)> ended;
    };
    void frame(const Hooks& hooks, std::array<std::vector<int32_t>, 4>& out);                 // one interleaved buffer for each device, 144 frames
private:
    uint32_t rate_;
};

class Sink {                                                     // takes frames of 3 ms at the pace they are heard and calls `tick` for the next
public:
    virtual ~Sink() = default;
    using Tick = std::function<void(std::vector<int32_t>& tv, std::vector<int32_t>& gamepad)>;
    virtual bool start(Tick tick) = 0;
    virtual void stop() = 0;
};
std::unique_ptr<Sink> make_nue_sink(float gamepad_level);        // over host_sound: a Ticker of 3 ms gives the pace, a Push plays

}  // namespace nue::legacy::wiiu::ax
