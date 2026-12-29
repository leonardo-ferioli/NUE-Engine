// The DMA that plays what the game has mixed (0x0C005030 to 0x0C00503A): 32 bytes, eight stereo frames, at a time, right before left, at the console's audio clock.
//
// Address and length are taken over when it starts and whenever a buffer is over, and each time the interrupt says that the game may write those of the next one. That is
// the heartbeat of a game's sound, and of many a game.
#pragma once
#include "interface/beat.hpp"
#include "nue_legacy/dol/audio/audio.hpp"

#include <cstdint>
#include <functional>

namespace nue::legacy::dol::audio {

class AudioDma {
public:
    AudioDma(Machine& machine, SoundSink& sink, bool wii, std::function<void()> interrupt);
    ~AudioDma() { stop(); }
    AudioDma(const AudioDma&) = delete;
    AudioDma& operator=(const AudioDma&) = delete;

    static bool mine(uint32_t offset) { return offset == 0x30 || offset == 0x32 || offset == 0x36 || offset == 0x3A; }
    uint16_t read(uint32_t offset) const;
    void write(uint32_t offset, uint16_t value);
    void set_rate(uint32_t nominal) { rate_ = nominal; beat_.set_rate(nominal); }
    void reset() { control_ = 0; stop(); }

private:
    static constexpr uint32_t kFrames = 8, kBlock = 32;
    void take_over();
    void block();
    void stop();
    Machine& machine_;
    SoundSink& sink_;
    const uint16_t high_bits_;
    const std::function<void()> interrupt_;
    Beat beat_;
    uint32_t rate_ = 48000;
    uint32_t next_ = 0;                                             // as the game wrote it
    uint16_t control_ = 0;                                          // bit 15: play; the length in blocks
    uint32_t at_ = 0, left_ = 0;                                    // of the buffer that plays
    Clock::Event started_ = 0;
    bool told_ = false;
};

}  // namespace nue::legacy::dol::audio
