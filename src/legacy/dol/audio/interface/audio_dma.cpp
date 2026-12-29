#include "interface/audio_dma.hpp"

#include "common/note.hpp"
#include "nue_legacy/ppc/big_endian.hpp"

#include <utility>

namespace nue::legacy::dol::audio {
namespace {
constexpr uint16_t kPlay = 0x8000;
// The first interrupt comes a moment after the start. Dolphin found that games crash when it comes while they still set themselves up: fewer than 87 cycles of the processor.
constexpr uint64_t kStartTicks = 17;
}  // namespace

AudioDma::AudioDma(Machine& machine, SoundSink& sink, bool wii, std::function<void()> interrupt)
    : machine_(machine), sink_(sink), high_bits_(wii ? 0x1FFF : 0x3FF), interrupt_(std::move(interrupt)), beat_(machine.clock, kFrames, [this] { block(); }) {}

uint16_t AudioDma::read(uint32_t offset) const {
    switch (offset) {
        case 0x30: return uint16_t(next_ >> 16);
        case 0x32: return uint16_t(next_);
        case 0x36: return control_;
        default: return uint16_t(left_ ? left_ - 1 : 0);            // without the block that plays: games wait for the 0
    }
}

void AudioDma::write(uint32_t offset, uint16_t value) {
    switch (offset) {
        case 0x30: next_ = (next_ & 0xFFFF) | uint32_t(value & high_bits_) << 16; break;
        case 0x32: next_ = (next_ & 0xFFFF0000) | (value & 0xFFE0); break;
        case 0x36: {
            const bool played = control_ & kPlay;
            control_ = value;
            if (!(value & kPlay)) stop();
            else if (!played) {
                take_over();
                beat_.start();
                started_ = machine_.clock.after(kStartTicks, [this] { started_ = 0; interrupt_(); });
            }
            break;
        }
        default: break;                                             // the count of blocks is there to be read
    }
}

void AudioDma::take_over() {
    at_ = next_;
    left_ = control_ & 0x7FFF;
}

void AudioDma::stop() {
    beat_.stop();
    if (started_) machine_.clock.cancel(started_);
    started_ = 0;
    left_ = 0;
}

void AudioDma::block() {
    if (left_) {
        int16_t frames[2 * kFrames] = {};
        if (const uint8_t* from = machine_.memory.at(at_, kBlock)) {
            for (uint32_t f = 0; f < kFrames; ++f) {
                frames[2 * f] = ppc::from_be<int16_t>(from + 4 * f + 2);
                frames[2 * f + 1] = ppc::from_be<int16_t>(from + 4 * f);
            }
        } else {
            if (!told_) DOL_AUDIO_LOG(NUE_LOG_WARN, "the sound that is to be played is not in memory: %08X", unsigned(at_));
            told_ = true;
        }
        at_ += kBlock;
        --left_;
        sink_.push(frames, rate_);
    }
    if (left_) return;
    take_over();                                                    // a buffer without blocks brings nothing but the interrupt
    interrupt_();
}

}  // namespace nue::legacy::dol::audio
