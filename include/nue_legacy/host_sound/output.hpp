// Sound of a console on its way to NUE's mixer. Two clocks never agree: the console's and the device's. Either one may lead:
//
//   Pull   the device leads: it asks for blocks at the pace they are heard, and the console makes them then (PlayStation 3's cellAudio)
//   Push   the console leads: it gives what it has made when its own clock says so (the audio DMA of GameCube and Wii, AX of the Wii U). A ring between the two is kept
//          at the wanted length by playing at most half a percent faster or slower, which nobody hears
//
// On a machine without a sound device, and after set_silent(true), a clock takes the place of the device: the console goes on at the right pace.
// Voices go before nue_shutdown(), and before the port's own mixer if they play on it. The README of src/legacy/host_sound has the details.
#pragma once
#include <cstdint>
#include <functional>
#include <memory>
#include <span>

namespace nue::legacy::host_sound {

struct Format { uint32_t channels = 2; /* 1, 2, 4, 6 or 8: front pair, centre, low, back pair, side pair */ uint32_t rate = 48000; };

class Pull {
public:
    using Fill = std::function<void(std::span<float> interleaved)>;             // exactly one block. On the device's thread: no waits, no memory
    static std::unique_ptr<Pull> create(const Format& format, uint32_t block_frames, Fill fill);     // null: a wrong format
    virtual ~Pull() = default;                                                  // `fill` is not running, and will not run again
    virtual void start() = 0;
    virtual void stop() = 0;                                                    // `fill` is not running, unless it is `fill` that calls. Hold nothing here that `fill` waits for
    virtual uint32_t latency_frames() const = 0;                                // from a block's making to its sound
};

class Push {
public:
    static std::unique_ptr<Push> create(const Format& format, uint32_t latency_ms = 40);
    virtual ~Push() = default;
    // Never waits. A ring that is full loses its oldest sound, an empty one is silent; both are counted. push() and set_rate() belong to one thread at a time.
    virtual void push(std::span<const float> interleaved) = 0;
    virtual void push(std::span<const int16_t> interleaved) = 0;
    virtual void set_rate(uint32_t rate) = 0;                                   // of what comes from now on
    virtual void set_level(float left, float right) = 0;
    struct State { uint32_t waiting = 0; /* frames in the ring */ float ratio = 1; /* how fast it plays now: 0.995 to 1.005 */ uint64_t lost = 0, silent = 0; /* frames */ };
    virtual State state() const = 0;
};

// Calls `tick` every `nanoseconds` on a thread of its own, without drift: after a late one the next come sooner, up to 100 ms; what is later than that is left out.
class Ticker {
public:
    static std::unique_ptr<Ticker> start(uint64_t nanoseconds, std::function<void()> tick);          // null: no time, no `tick`, or no thread to be had
    virtual ~Ticker() = default;                                                // `tick` has ended
};

void set_silent(bool on);                                                       // for tests, before create()
// The mixer these voices play on: the port's own, or one that this module makes when it is first needed. For ports and for tests that render by hand.
void set_mixer(void* nue_mixer_handle);
// How many channels a voice made now would be heard on: 2, 6 or 8 on a mixer of this module, the port's own number on its mixer. For consoles that fold their sound themselves;
// another number of channels than this is folded here.
uint32_t output_channels();

}  // namespace nue::legacy::host_sound
