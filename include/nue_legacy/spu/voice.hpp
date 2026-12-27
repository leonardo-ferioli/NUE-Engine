// The voice that the PlayStation's sound chip, the PlayStation 2's (two of those, grown) and the PSP's software mixer have in common: 16-byte ADPCM blocks with loop flags, a pitch counter with 4-point Gaussian
// interpolation, an attack / decay / sustain / release envelope, volumes that can sweep, a noise generator. The register map around it, the number of voices, the output rate and the memory are each
// console's audio module's. All arithmetic is in integers and is the same on every host.
#pragma once

#include <cstdint>

namespace nue::legacy::spu {

// Sound memory, by byte address. The owner wraps addresses and sees every access (interrupt addresses).
class SoundMemory {
public:
    virtual ~SoundMemory() = default;
    virtual void read_block(uint32_t address, uint8_t block[16]) = 0;            // `address` is a multiple of 16
    virtual int16_t read(uint32_t address) = 0;
    virtual void write(uint32_t address, int16_t value) = 0;
};

// The counter behind envelopes and volume sweeps: 5 bits of shift, 2 of step, a direction and a curve, as every rate register of the chip encodes them.
struct Rate { uint8_t shift = 0, step = 0; bool decrease = false, exponential = false; };
class RateCounter {
public:
    void start(Rate rate) { rate_ = rate; wait_ = 0; }
    // One output sample: the new level, starting from `level`, kept in [low, high].
    int32_t advance(int32_t level, int32_t low, int32_t high);
private:
    Rate rate_;
    uint32_t wait_ = 0;
};

class Envelope {
public:
    enum class Phase : uint8_t { off, attack, decay, sustain, release };
    // The two registers as the PlayStation has them. adsr1: 0-3 sustain level, 4-7 decay shift, 8-9 attack step, 10-14 attack shift, 15 attack curve.
    // adsr2: 0-4 release shift, 5 release curve, 6-7 sustain step, 8-12 sustain shift, 14 sustain direction (1 = down), 15 sustain curve.
    void set(uint16_t adsr1, uint16_t adsr2);
    uint16_t adsr1() const { return adsr1_; }
    uint16_t adsr2() const { return adsr2_; }
    void key_on();                                     // from level 0, into the attack
    void key_off();                                    // into the release, from wherever it is
    void stop() { phase_ = Phase::off; level_ = 0; }
    void set_level(int16_t level) { level_ = level; }   // the register can be written
    int16_t level() const { return int16_t(level_); }  // 0 to 0x7FFF
    Phase phase() const { return phase_; }
    int16_t step();                                    // one output sample
private:
    void enter(Phase phase);
    uint16_t adsr1_ = 0, adsr2_ = 0;
    Phase phase_ = Phase::off;
    int32_t level_ = 0;
    RateCounter counter_;
};

// A volume register: bit 15 clear, the value times two; bit 15 set, a sweep (bit 14 curve, 13 direction, 12 phase, 2-6 shift, 0-1 step).
class Volume {
public:
    void set(uint16_t value);
    uint16_t value() const { return register_; }
    int16_t level() const { return int16_t(level_); }  // now: -0x8000 to 0x7FFF
    void step();                                       // one output sample
private:
    uint16_t register_ = 0;
    int32_t level_ = 0;
    bool sweep_ = false, inverted_ = false;
    RateCounter counter_;
};

// The noise generator, one per chip (per core on the PlayStation 2). `clock` is the 6-bit field of the control register: shift in bits 2-5, step in 0-1.
class Noise {
public:
    void set_clock(uint8_t clock) { clock_ = clock & 63; }
    int16_t step();                                    // one output sample
    int16_t level() const { return level_; }
private:
    uint8_t clock_ = 0;
    int32_t timer_ = 0;
    int16_t level_ = 1;
};

// (a * b + 0x4000) >> 15 would be the rounded product; the chip cuts: (a * b) >> 15.
inline int32_t scale(int32_t sample, int32_t volume) { return (sample * volume) >> 15; }
inline int16_t clip16(int32_t v) { return int16_t(v < -32768 ? -32768 : v > 32767 ? 32767 : v); }

class Voice {
public:
    // Registers. Addresses are bytes in sound memory.
    uint32_t start = 0;                                // where key_on begins
    uint32_t loop = 0;                                 // where an end block with the repeat flag goes; blocks with the loop-start flag set it unless the program wrote it after key_on (loop_written)
    bool loop_written = false;
    uint16_t pitch = 0;                                // 0x1000: one sample of the sound per output sample
    uint16_t max_pitch = 0x3FFF;
    Volume left, right;
    Envelope envelope;

    void key_on();
    void key_off() { envelope.key_off(); }

    // One output sample, before the left and right volumes, after the envelope. `modulator`: the output of the voice before this one when this one is modulated by it, or null.
    // `noise`: the noise level that replaces the sound, or null; the sound still advances. A voice whose envelope is off still advances too, and still reads memory.
    int16_t step(SoundMemory& memory, const int16_t* modulator, const int16_t* noise);

    int16_t output() const { return output_; }         // what the last step gave: the next voice's modulator
    uint32_t address() const { return address_; }      // of the block that plays now
    bool ended() const { return ended_; }              // an end block was finished since key_on
    void clear_ended() { ended_ = false; }

private:
    void next_block(SoundMemory& memory);
    uint32_t address_ = 0;
    uint32_t position_ = 0;                            // 4.12 fixed point inside the decoded block
    int16_t samples_[3 + 28] = {};                     // the last three of the block before, then the block
    int16_t old_ = 0, older_ = 0;                      // of the decoder
    int16_t output_ = 0;
    uint8_t flags_ = 0;
    bool ended_ = false, first_ = false;
};

// Four neighbouring samples at `fraction` (0 to 255, the top 8 bits of the 12 of the position), oldest first, through the chip's filter of 512 numbers.
int16_t interpolate(const int16_t samples[4], unsigned fraction);

}  // namespace nue::legacy::spu
