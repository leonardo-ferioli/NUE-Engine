// The console's sound mixer: ports of 2 or 8 channels, blocks of 256 big-endian floats at 48,000 Hz.
#pragma once
#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <span>

namespace nue::legacy::ps3::audio {

inline constexpr uint32_t kBlock = 256, kPorts = 8, kRate = 48000;

class Sink {                                                     // where a mixed block goes; it asks for them at the pace they are heard
public:
    virtual ~Sink() = default;
    using Pull = std::function<void(std::span<float> interleaved)>;                          // fill kBlock frames
    virtual bool start(uint32_t channels, Pull pull) = 0;
    virtual void stop() = 0;
};
std::unique_ptr<Sink> make_nue_sink();                           // over host_sound::Pull: the device asks for blocks, or a clock on a machine without sound

struct Port {
    bool open = false, running = false;
    uint32_t channels = 2, blocks = 8;
    std::span<const uint8_t> ring;                               // blocks * kBlock * channels floats
    float level = 1;
    uint64_t read = 0;                                           // the block that is heard next, counted from the start
};
class Mixer {
public:
    explicit Mixer(uint32_t channels) : channels_(channels) {}
    std::array<Port, kPorts>& ports() { return ports_; }
    // Mixes the next block of every running port and moves them on. `advanced` is told which ports did.
    void mix(std::span<float> out, const std::function<void(uint32_t port, uint32_t index)>& advanced);
private:
    uint32_t channels_;
    std::array<Port, kPorts> ports_;
};

}  // namespace nue::legacy::ps3::audio
