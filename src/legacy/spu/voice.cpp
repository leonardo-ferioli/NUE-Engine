// One voice of the chip: it reads blocks of ADPCM a few samples ahead, walks through the samples at its pitch, interpolates, and multiplies with its envelope.
#include "nue_legacy/spu/voice.hpp"

#include "adpcm.hpp"

namespace nue::legacy::spu {

namespace {

// How far the voice moves in one output sample, in 4096ths. The modulator is a factor from 0 to 2 (its lowest bit does not count); a pitch of 0x8000 and more is then taken as negative, and the product keeps 16 bits.
uint32_t pitch_step(uint16_t pitch, const int16_t* modulator, uint16_t max_pitch) {
    uint32_t step = pitch;
    if (modulator) {
        const int32_t factor = (int32_t(*modulator) + 0x8000) & 0xFFFE;
        step = uint32_t((int32_t(int16_t(pitch)) * factor) >> 15) & 0xFFFF;
    }
    return step < max_pitch ? step : max_pitch;
}

}  // namespace

void Voice::key_on() {
    starting_ = true;
    waiting_ = key_on_delay;
    loop_written = false;
    ended_ = false;
    envelope.key_on();
}

// Takes the block at `from`, or the second half of the one there.
void Voice::next_block(SoundMemory& memory, uint32_t from) {
    const bool middle = (from & 8) != 0;
    address_ = from & ~uint32_t(15);
    memory.read_block(address_, block_);
    if (middle) memory.read(address_ + 8);
    // Entered in the middle, the halfword at 8 is taken for a header before the real one is: its shift and filter hold for the first four samples, and its loop start counts like the real one's.
    header_ = middle ? block_[8] : block_[0];
    halfword_ = middle ? 4 : 0;
    const unsigned flags = block_[1] | (middle ? block_[9] : 0u);
    if ((flags & 4) != 0 && !loop_written) loop = address_;
}

void Voice::next_samples(SoundMemory& memory) {
    if (halfword_ >= 7) next_block(memory, (block_[1] & 1) != 0 ? loop : address_ + 16);
    if (halfword_ == 3) memory.read(address_ + 8);
    int16_t four[4];
    decode_adpcm(header_, block_ + 2 + 2 * halfword_, samples_[(read_ - 2) & 15], samples_[(read_ - 1) & 15], four);
    for (unsigned i = 0; i < 4; ++i) samples_[(read_ + i) & 15] = four[i];
    read_ += 4;
    header_ = block_[0];
    if (++halfword_ == 7 && (block_[1] & 1) != 0) {
        ended_ = true;
        if ((block_[1] & 2) == 0) envelope.stop();
    }
}

int16_t Voice::step(SoundMemory& memory, const int16_t* modulator, const int16_t* noise) {
    if (starting_) {
        loop_written = false;
        next_block(memory, start);
        if (waiting_ > 2) {
            --waiting_;
            envelope.hold();
            return output_ = 0;
        }
        starting_ = false;
        position_ = read_;
        fraction_ = 0;
        next_samples(memory);
        next_samples(memory);
    } else {
        // One halfword at a time, when four samples or fewer are left that were not heard yet: enough for the fastest pitch, four samples for each one put out.
        if (read_ - position_ <= 8) next_samples(memory);
        fraction_ += pitch_step(pitch, modulator, max_pitch);
        position_ += fraction_ >> 12;
        fraction_ &= 0xFFF;
        while (int32_t(read_ - position_) < 4) next_samples(memory);       // only with a max_pitch above that
    }

    int32_t level = 0;
    if (waiting_ != 0) {
        --waiting_;
        envelope.hold();
    } else {
        level = envelope.step();
    }
    int32_t sample;
    if (noise) {
        sample = *noise;
    } else {
        int16_t four[4];
        for (unsigned i = 0; i < 4; ++i) four[i] = samples_[(position_ + i) & 15];
        sample = interpolate(four, fraction_ >> 4);
    }
    return output_ = clip16(scale(sample, level));
}

}  // namespace nue::legacy::spu
