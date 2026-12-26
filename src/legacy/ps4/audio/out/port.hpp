// An output port: a stream of grains that the title's audio thread hands over one at a time. The call that hands one over waits until there is room, and that wait is the
// clock of the title's sound: it has to last what a grain lasts, whatever the device does.
#pragma once
#include <cstdint>
#include <memory>

namespace nue::legacy::ps4::audio {

enum class Sample : uint8_t { S16, Float };
struct PortFormat {
    Sample sample = Sample::S16;
    uint32_t channels = 2;
    bool standard_order = false;          // 8 channels: L R C LFE Lb Rb Ls Rs, instead of the console's L R C LFE Ls Rs Lb Rb
    uint32_t rate = 48000, grain = 256;   // frames
    uint32_t frame_bytes() const { return channels * (sample == Sample::S16 ? 2 : 4); }
};
// `parameter` is the last argument of sceAudioOutOpen: the format in its low byte. False: a number the console does not have.
bool read_format(uint32_t parameter, PortFormat& out);
bool valid_grain(uint32_t frames);        // 256 to 2048 in steps of 256

class Port {                              // out/port.cpp
public:
    virtual ~Port() = default;
    virtual const PortFormat& format() const = 0;
    virtual void output(const void* grain) = 0;            // copies it; waits while two are ahead. null: waits until all of them were played
    virtual void set_volume(uint32_t channel, float volume) = 0;
    virtual uint64_t frames_played() const = 0;
    virtual void stop() = 0;                               // any thread: nobody waits any more
};
std::unique_ptr<Port> open_port(const PortFormat& format);         // on audio::mixer(), or on a clock when there is none

}  // namespace nue::legacy::ps4::audio
