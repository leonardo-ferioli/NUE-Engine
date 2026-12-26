// The audio of the Switch: the renderer that titles describe their mix to (audren:u), plain output (audout:u), Opus packets (hwopus). The renderer knows no guest: its
// addresses are pointers, as they are on this console for the title too.
#pragma once
#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace nue::legacy::nx {

class Host;

struct RendererParameters {                     // as the title sends it, 0x34 bytes
    int32_t sample_rate = 48000, sample_count = 240, mix_buffers = 0, submixes = 0, voices = 0, sinks = 0, effects = 0, performance_frames = 0;
    uint8_t voice_drop = 0, reserved = 0, device = 0, execution_mode = 0;
    int32_t splitters = 0, splitter_destinations = 0;
    uint32_t external_context_bytes = 0, revision = 0;                                      // "REV0" + n
};
static_assert(sizeof(RendererParameters) == 0x34);

class AudioRenderer {
public:
    static std::unique_ptr<AudioRenderer> create(const RendererParameters& parameters, std::string* error);
    virtual ~AudioRenderer() = default;
    static uint64_t work_buffer_bytes(const RendererParameters& parameters);
    // One RequestUpdate: the title's blocks in, its answers out, both with the header and section sizes of its revision. Returns the console's result code.
    virtual uint32_t update(std::span<const uint8_t> in, std::span<uint8_t> out, std::span<uint8_t> performance) = 0;
    virtual void start() = 0;
    virtual void stop() = 0;
    // One frame (sample_count samples) of the device sink: 6 channels in the console's order, or 2 when the title's sink has 2. False: there is no device sink.
    virtual bool render(std::vector<int16_t>& interleaved, uint32_t& channels) = 0;
};

// Where finished sound goes. `write` takes interleaved frames at 48000 or 32000 a second and may wait until there is room; it is called on the layer's audio thread.
class AudioOutput {
public:
    virtual ~AudioOutput() = default;
    virtual void write(std::span<const int16_t> interleaved, uint32_t channels, uint32_t rate) = 0;
};
std::unique_ptr<AudioOutput> create_mixer_output();                                         // NUE's mixer, nue/mixer.h

// Packets of Opus, one at a time. NUE's audio module has no call for it yet (docs/REQUESTS_arm.md): the default implementation answers false.
class OpusDecoder {
public:
    virtual ~OpusDecoder() = default;
    virtual bool decode(std::span<const uint8_t> packet, std::span<int16_t> interleaved, uint32_t& frames) = 0;
    virtual void reset() = 0;
};
using OpusFactory = std::function<std::unique_ptr<OpusDecoder>(uint32_t rate, uint32_t channels)>;

// nue_legacy_switch_audio_guest: the services audren:u, audout:u, hwopus and audctl's answers. Before System::create().
void add_audio(Host& host, AudioOutput& output, OpusFactory opus = {});

}  // namespace nue::legacy::nx
