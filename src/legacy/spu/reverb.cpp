// One turn of the reverb unit is one sample of one side at half the output rate. In a turn it makes fourteen accesses to sound memory, always in the same order, which is visible where two registers point at the
// same cell. With the switch off the four writes become reads.
//
//   what comes in + the wall (a cell of the same side, and one of the other)  ->  two reflections, each blended with its own last value
//   four taps on what was written there                                       ->  the early echoes
//   two all-pass filters in a row                                             ->  the tail
#include "nue_legacy/spu/reverb.hpp"

#include "reverb_filter.hpp"

namespace nue::legacy::spu {

namespace {

int32_t product(int32_t value, int32_t volume) { return (value * volume) >> 14; }      // one bit more than the result needs

// The other sign of an all-pass volume.
int32_t negative(int32_t volume) { return volume == -0x8000 ? 0x7FFF : -volume; }

// A reflection: `vIIR` of what comes in and the rest of what was there. At the lowest volume the chip has the wrong sign for the rest.
int32_t blend(int32_t in, int32_t before, int32_t volume) {
    int32_t rest;
    if (volume == -0x8000) rest = before == -0x8000 ? 0 : product(before, -0x10000);
    else rest = product(before, (0x8000 - volume) & ~1);
    return half_clip(product(in, volume) + rest);
}

}  // namespace

void Reverb::set_area(uint32_t begin, uint32_t end) {
    begin_ = begin;
    end_ = end;
    position_ = begin;
}

// The chip adds the offset, as a number without a sign, to its place in the area, and takes the size of the area off once when that is past the end. A negative offset is past the end by itself, so it lands one
// size of the area below where it was meant to.
uint32_t Reverb::place(int32_t offset) const {
    int64_t address = int64_t(position_) + offset;
    if (address >= int64_t(end_) || (offset < 0 && address >= 0)) address -= int64_t(end_) - int64_t(begin_);
    return uint32_t(address);
}

int16_t Reverb::turn(SoundMemory& memory, bool writes, unsigned side, int32_t in) {
    using R = ReverbRegister;
    const auto offset = [&](R left, unsigned which) { return registers_[unsigned(left) + which]; };           // the right side's register follows the left side's
    const auto load = [&](int32_t at) { return int32_t(memory.read(place(at))); };
    const auto store = [&](int32_t at, int32_t value) {
        if (writes) memory.write(place(at), int16_t(value));
        else memory.read(place(at));
    };
    const int32_t vWALL = volume(R::vWALL), vIIR = volume(R::vIIR), vAPF1 = volume(R::vAPF1), vAPF2 = volume(R::vAPF2);
    const int32_t wet = product(in, volume(side == 0 ? R::vLIN : R::vRIN));

    const int32_t same = half_clip(wet + product(load(offset(R::dLSAME, side)), vWALL));
    const int32_t same_before = load(offset(R::mLSAME, side) - 2);
    const int32_t different = half_clip(wet + product(load(offset(R::dLDIFF, side ^ 1)), vWALL));
    store(offset(R::mLSAME, side), blend(same, same_before, vIIR));
    const int32_t different_before = load(offset(R::mLDIFF, side) - 2);
    int32_t sum = product(load(offset(R::mLCOMB1, side)), volume(R::vCOMB1));
    store(offset(R::mLDIFF, side), blend(different, different_before, vIIR));
    sum += product(load(offset(R::mLCOMB2, side)), volume(R::vCOMB2));
    sum += product(load(offset(R::mLCOMB3, side)), volume(R::vCOMB3));
    sum += product(load(offset(R::mLCOMB4, side)), volume(R::vCOMB4));
    const int32_t first = load(offset(R::mLAPF1, side) - registers_[unsigned(R::dAPF1)]);
    const int32_t second = load(offset(R::mLAPF2, side) - registers_[unsigned(R::dAPF2)]);

    int32_t out = half_clip(sum + product(first, negative(vAPF1)));
    store(offset(R::mLAPF1, side), out);
    out = half_clip(product(out, vAPF1) + first * 2 + product(second, negative(vAPF2)));
    store(offset(R::mLAPF2, side), out);
    return int16_t(half_clip(product(out, vAPF2) + second * 2));
}

void Reverb::step(SoundMemory& memory, bool writes, int16_t left, int16_t right, int32_t* out_left, int32_t* out_right) {
    const uint32_t now = at_++;
    const unsigned side = now & 1, other = side ^ 1;
    in_[0][now & 63] = left;
    in_[1][now & 63] = right;
    const bool empty = begin_ >= end_;
    out_[side][now & 63] = empty ? int16_t(0) : turn(memory, writes, side, reverb_filter_in(in_[side], now));
    if (side == 1 && !empty) {
        position_ += 2;
        if (position_ >= end_) position_ = begin_;
    }
    int32_t wet[2];
    wet[side] = reverb_filter_out(out_[side], now);
    wet[other] = out_[other][(now - 19) & 63];         // between two of its samples only the middle of the filter counts
    *out_left = wet[0];
    *out_right = wet[1];
}

}  // namespace nue::legacy::spu
