// Where the sound goes. It asks for frames at the pace they are heard: interleaved floats at 48,000 Hz or the stream's own rate.
#pragma once
#include <cstdint>
#include <memory>

namespace nue::legacy::xone::audio {

struct OutputFormat { uint32_t channels, rate; };

class Output {
public:
    // Fill `frames` frames. On the device's thread: no waits, no memory.
    using Pull = void (*)(void* user, float* out, uint32_t frames);
    virtual ~Output() = default;                            // `pull` is not running, and will not run again
    virtual bool start() = 0;
    virtual void stop() = 0;                                // may let one more call end
    virtual int64_t latency() const = 0;                    // from a frame's delivery to its sound, in units of 100 ns
};
std::unique_ptr<Output> open_device(OutputFormat format, uint32_t latency_ms, Output::Pull pull, void* user);      // null: this machine has none
std::unique_ptr<Output> open_clock(OutputFormat format, Output::Pull pull, void* user);                             // nobody hears it, at the right pace

// What streams use: the device as the program configured it, or the clock when there is none. Tests give their own with set_output.
std::unique_ptr<Output> open_output(OutputFormat format, Output::Pull pull, void* user);
using OpenOutput = std::unique_ptr<Output> (*)(OutputFormat format, Output::Pull pull, void* user);
void set_output(OpenOutput open);

uint32_t device_channels();                                 // of the machine's own device: 2, 6 or 8

}  // namespace nue::legacy::xone::audio
