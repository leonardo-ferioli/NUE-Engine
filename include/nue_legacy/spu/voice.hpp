// The voice that the PlayStation's sound chip, the PlayStation 2's (two of those, grown) and the PSP's software mixer have in common: 16-byte ADPCM blocks with loop flags, a pitch counter with 4-point Gaussian
// interpolation, an attack / decay / sustain / release envelope, volumes that can sweep, a noise generator. The register map around it, the number of voices, the output rate and the memory are each
// console's audio module's. All arithmetic is in integers and is the same on every host.
//
// Every object here is stepped once per output sample, whether it is heard or not: the chip has one free-running count behind all its envelopes and sweeps, so a rate that steps every 64 samples does so on the
// same sample in every voice. Objects that are stepped together from the beginning, and never skipped, keep that. An owner that makes samples in batches first makes those up to the moment of a register write.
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
    // The count goes on: only the rate changes. `inverted`: the phase bit of a volume sweep: an increase goes to the lowest level, a decrease comes up to zero from below.
    void start(Rate rate, bool inverted = false) { rate_ = rate; inverted_ = inverted; }
    // One output sample: the new level, starting from `level`, kept in [low, high]. A linear decrease can pass zero by up to one step; it is at zero one sample later.
    int32_t advance(int32_t level, int32_t low, int32_t high);
    // One output sample in which nothing uses the rate.
    void idle() { ++wait_; }
private:
    Rate rate_;
    bool inverted_ = false;
    uint32_t wait_ = 0;                                // samples since the beginning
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
    void stop() { phase_ = Phase::off; level_ = 0; stopped_ = true; }            // at once, and silent until the next key_on
    // The register can be written: the envelope goes on from there in the phase it is in. One whose release has ended sounds again and fades again; one that was stopped stays silent.
    void set_level(int16_t level) { level_ = level; if (level != 0 && phase_ == Phase::off && !stopped_) enter(Phase::release); }
    int16_t level() const { return int16_t(level_); }  // 0 to 0x7FFF; below zero after such a write, and for one sample at the end of a linear fall
    Phase phase() const { return phase_; }             // off: the release is over, or stop()
    int16_t step();                                    // one output sample: moves on, and gives the level that this sample is multiplied with
    void hold();                                       // one output sample of waiting (after a key on, before the attack): the level is 0
private:
    void enter(Phase phase);
    uint16_t adsr1_ = 0, adsr2_ = 0;
    Phase phase_ = Phase::off;
    bool stopped_ = true;
    int32_t level_ = 0;
    RateCounter counter_;
};

// A volume register: bit 15 clear, the value times two; bit 15 set, a sweep (bit 14 curve, 13 direction, 12 phase, 2-6 shift, 0-1 step).
class Volume {
public:
    // A sweep starts from the level of the last step(): a fixed value that was written after it is lost, as on the chip.
    void set(uint16_t value);
    uint16_t value() const { return register_; }
    int16_t level() const { return int16_t(level_); }  // now: -0x8000 to 0x7FFF
    void step();                                       // one output sample
private:
    uint16_t register_ = 0;
    int32_t level_ = 0, stepped_ = 0;                  // stepped_: what the last step() left
    bool sweep_ = false;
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
    uint32_t timer_ = 0;                               // samples since the beginning
    int16_t level_ = 1;
};

// (a * b + 0x4000) >> 15 would be the rounded product; the chip cuts: (a * b) >> 15.
inline int32_t scale(int32_t sample, int32_t volume) { return (sample * volume) >> 15; }
inline int16_t clip16(int32_t v) { return int16_t(v < -32768 ? -32768 : v > 32767 ? 32767 : v); }

class Voice {
public:
    // Registers. Addresses are bytes in sound memory, in units of 8: with bit 3 set the voice enters its block in the middle and plays the last 12 samples of it.
    uint32_t start = 0;                                // where key_on begins; taken a little after it (see key_on_delay)
    uint32_t loop = 0;                                 // where an end block with the repeat flag goes; blocks with the loop-start flag set it unless the program wrote it after key_on (loop_written)
    bool loop_written = false;
    uint16_t pitch = 0;                                // 0x1000: one sample of the sound per output sample. 0 stops the voice: it neither plays on nor reads
    uint16_t max_pitch = 0x3FFF;
    // Silent output samples between key_on and the first step of the attack. The PlayStation's chip takes 4: in each of the first 3 it reads the first block again, from what `start` says by then and with
    // loop_written cleared; in the last 2 of the 4 the sound already runs. A mixer in software that starts at once has 0.
    uint8_t key_on_delay = 4;
    // The owner multiplies with left.level() and right.level(), and steps both, once per output sample. step() below does not touch them.
    Volume left, right;
    Envelope envelope;

    void key_on();
    void key_off() { envelope.key_off(); }

    // One output sample, before the left and right volumes, after the envelope. `modulator`: the output of the voice before this one when this one is modulated by it, or null.
    // `noise`: the noise level that replaces the sound, or null; the sound still advances. A voice whose envelope is off still advances too, and still reads memory.
    //
    // It reads 4 to 8 samples ahead of what it plays, as the chip does, and the flags of a block count when their part of it is read, not when it is heard: the loop start with the first 4 samples, the end
    // (ended(), and silence when the block does not repeat) with the last 4, the address of `loop` with the block after it. The memory sees read_block(block) with the first 4 samples, and read(block + 8) with
    // the fourth 4: the moments at which an interrupt address in the first and in the second half of the block matches.
    int16_t step(SoundMemory& memory, const int16_t* modulator, const int16_t* noise);

    int16_t output() const { return output_; }         // what the last step gave: the next voice's modulator
    uint32_t address() const { return address_; }      // of the block that is being read. It runs on past the end of the memory: the owner wraps it
    bool ended() const { return ended_; }              // the end of an end block was read since key_on
    void clear_ended() { ended_ = false; }

private:
    void next_block(SoundMemory& memory, uint32_t from);
    void next_samples(SoundMemory& memory);            // the four of one halfword
    uint32_t address_ = 0;
    uint8_t block_[16] = {};
    uint8_t header_ = 0;                               // shift and filter for the next four samples
    uint8_t halfword_ = 7;                             // of the seven of the block, the one to read next; 7: the block is used up
    uint8_t waiting_ = 0;                              // what is left of key_on_delay
    bool starting_ = false;                            // the first block is still to be taken
    bool ended_ = false;
    int16_t samples_[16] = {};                         // the last ones read, by number modulo 16. The last two are the decoder's memory, which a key on does not clear
    uint32_t read_ = 4;                                // the number of the next sample to read
    uint32_t position_ = 0;                            // the number of the oldest of the four samples that are heard now
    uint32_t fraction_ = 0;                            // between samples, in 4096ths
    int16_t output_ = 0;
};

// Four neighbouring samples at `fraction` (0 to 255, the top 8 bits of the 12 of the position), oldest first, through the chip's filter of 512 numbers.
int16_t interpolate(const int16_t samples[4], unsigned fraction);

}  // namespace nue::legacy::spu
