// The registers at 0x0C006C00. They belong to the sound that comes from the disc: whether its clock runs, at which rate, how loud, and how many frames have gone by, with an
// interrupt at a number of them. The rate of the DMA (dsp_interface.cpp) is set here too.
//
// The frames are counted as long as the clock runs, whether the drive plays anything or not: the SDK measures the edges of this counter against the time base while it starts,
// and only goes on when the first frame at 48 kHz after one at 32 kHz comes as soon as the console's clocks make it come.
#include "common/audio_clock.hpp"
#include "common/note.hpp"
#include "interface/beat.hpp"
#include "nue_legacy/dol/audio/audio.hpp"

#include <array>
#include <cstdint>
#include <memory>
#include <utility>

namespace nue::legacy::dol {
namespace audio {
namespace {
constexpr uint32_t kControl = 0x00, kVolume = 0x04, kCounter = 0x08, kTiming = 0x0C;
constexpr uint32_t kPlay = 1 << 0, k48 = 1 << 1, kMask = 1 << 2, kDone = 1 << 3, kHold = 1 << 4 /* the counter does not raise */, kClear = 1 << 5, kDma32 = 1 << 6;
constexpr uint32_t kStays = kPlay | k48 | kMask | kHold | kDma32;
constexpr uint32_t kFrames = 28;                                    // of a block on the disc

class AiDevice final : public AudioInterface {
public:
    AiDevice(Machine machine, DspInterface& dsp, SoundSink& sink)
        : machine_(machine), dsp_(dsp), sink_(sink), beat_(machine_.clock, kFrames, [this] { block(); }), period_(frame_period(machine_.clock.rate(), 32000)) {
        beat_.set_rate(32000);
        dsp_.set_rate(48000);
    }
    ~AiDevice() override { drop_match(); }

    void set_stream(Fetch fetch) override { fetch_ = std::move(fetch); }

    uint32_t read(uint32_t offset, uint32_t size) override {
        const uint32_t value = read_word(offset & ~3u);
        return size == 4 ? value : value >> 8 * (4 - size - (offset & 3)) & (size == 2 ? 0xFFFF : 0xFF);
    }
    void write(uint32_t offset, uint32_t value, uint32_t size) override {
        if (size != 4) {
            if (seen_.first(0x10000 | offset)) DOL_AUDIO_LOG(NUE_LOG_WARN, "%u bytes are written to a register of 32 bits (0C006C%02X): left out", unsigned(size), unsigned(offset));
            return;
        }
        switch (offset) {
            case kControl: set_control(value); return;
            case kVolume: volume_ = value & 0xFFFF; return;
            case kTiming: timing_ = value; match(); return;
            default: break;                                         // the counter is for reading
        }
        if (seen_.first(0x20000 | offset)) DOL_AUDIO_LOG(NUE_LOG_WARN, "0C006C%02X is written (%08X), which does nothing", unsigned(offset), unsigned(value));
    }

private:
    uint32_t read_word(uint32_t offset) {
        switch (offset) {
            case kControl: return control_ | (done_ ? kDone : 0);
            case kVolume: return volume_;
            case kCounter: return counter();
            case kTiming: return timing_;
            default: break;
        }
        if (seen_.first(offset)) DOL_AUDIO_LOG(NUE_LOG_WARN, "a register of the audio interface that has no name is read (0C006C%02X): 0", unsigned(offset));
        return 0;
    }

    void set_control(uint32_t value) {
        if (value & kDone) done_ = false;
        const uint32_t changed = control_ ^ (value & kStays);
        // The counter is settled at its last frame first, so that what comes after begins on the same edge: a new rate, or a new count.
        settle();
        if (value & kClear) counted_ = 0;
        control_ = value & kStays;
        if (changed & k48) {
            const uint32_t rate = value & k48 ? 48000 : 32000;
            period_ = frame_period(machine_.clock.rate(), rate);
            beat_.set_rate(rate);
        }
        if (changed & kDma32) dsp_.set_rate(value & kDma32 ? 32000 : 48000);
        if (changed & kPlay) {
            if (value & kPlay) { edge_ = machine_.clock.now(); beat_.start(); }
            else beat_.stop();
        }
        match();
        tell();
    }

    // ---- the counter: `counted_` frames were over at the time `edge_`
    uint64_t since_edge() const { return control_ & kPlay ? frames_in(period_, machine_.clock.now() - edge_) : 0; }
    uint32_t counter() const { return uint32_t(counted_ + since_edge()); }
    void settle() {
        const uint64_t frames = since_edge();
        counted_ += frames;
        edge_ += ticks_of(period_, frames);
    }

    // ---- its interrupt
    void drop_match() {
        if (match_) machine_.clock.cancel(match_);
        match_ = 0;
    }
    void match() {
        drop_match();
        if (!(control_ & kPlay)) return;
        const uint64_t frames = since_edge(), ahead = uint32_t(timing_ - uint32_t(counted_ + frames));
        match_ = machine_.clock.at(edge_ + ticks_of(period_, frames + (ahead ? ahead : uint64_t(1) << 32)), [this] {
            match_ = 0;
            if (!(control_ & kHold)) done_ = true;
            match();                                                // the next one is a whole turn of the counter away
            tell();
        });
    }
    void tell() { machine_.interrupts.set(Interrupt::Streaming, done_ && control_ & kMask); }

    // ---- the disc's sound
    void block() {
        std::array<int16_t, 2 * kFrames> frames{};
        if (!fetch_ || !fetch_({reinterpret_cast<uint8_t*>(frames.data()), sizeof(frames)})) return;
        sink_.stream(frames, control_ & k48 ? 48000 : 32000, float(volume_ & 0xFF) / 255.0f, float(volume_ >> 8 & 0xFF) / 255.0f);
    }

    Machine machine_;
    DspInterface& dsp_;
    SoundSink& sink_;
    Fetch fetch_;
    Beat beat_;
    FramePeriod period_;
    uint32_t control_ = 0, volume_ = 0, timing_ = 0;
    bool done_ = false;
    uint64_t counted_ = 0, edge_ = 0;
    Clock::Event match_ = 0;
    Seen seen_;
};
}  // namespace
}  // namespace audio

std::unique_ptr<AudioInterface> AudioInterface::create(Machine machine, DspInterface& dsp, SoundSink& sink) { return std::make_unique<audio::AiDevice>(machine, dsp, sink); }

}  // namespace nue::legacy::dol
