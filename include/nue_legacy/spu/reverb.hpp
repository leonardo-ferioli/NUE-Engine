// The reverb of the PlayStation's sound chip, which the PlayStation 2 has twice: reflections, four comb taps and two all-pass filters over a part of sound memory, at half the output rate, driven by 32
// registers. The register names and their order are the PlayStation's (0x1F801DC0 up); the PlayStation 2's module writes them by the same numbers, its address registers in full.
#pragma once

#include "nue_legacy/spu/voice.hpp"

namespace nue::legacy::spu {

enum class ReverbRegister : uint8_t {
    dAPF1, dAPF2, vIIR, vCOMB1, vCOMB2, vCOMB3, vCOMB4, vWALL, vAPF1, vAPF2, mLSAME, mRSAME, mLCOMB1, mRCOMB1, mLCOMB2, mRCOMB2, dLSAME, dRSAME, mLDIFF, mRDIFF, mLCOMB3, mRCOMB3, mLCOMB4, mRCOMB4,
    dLDIFF, dRDIFF, mLAPF1, mRAPF1, mLAPF2, mRAPF2, vLIN, vRIN, count
};

class Reverb {
public:
    // The work area, bytes in sound memory: [begin, end). It wraps from end to begin. The unit starts again at `begin`, also when the area is the one it had, as with a write to the chip's register.
    // An area without a cell in it: silence, and no memory is touched.
    void set_area(uint32_t begin, uint32_t end);
    // Offsets (names with d and m) in bytes; volumes (names with v) as the signed 16-bit register.
    void set(ReverbRegister which, int32_t value) { registers_[unsigned(which)] = value; }
    int32_t get(ReverbRegister which) const { return registers_[unsigned(which)]; }
    // `writes`: false when the chip's reverb switch is off: the work area is read and heard, not written.
    // One output sample in, one out (before the reverb's own output volume): the resampling to half the rate and back is inside.
    // The left side works in one sample, the right side in the next. What goes in comes out 38 samples later at the earliest, plus twice the distance in the work area (in halfwords) between the cell that the
    // sound is written to and the one it is read from. An address can be outside the area, as on the chip (an offset larger than the area, or a negative one): the owner of the memory wraps it.
    void step(SoundMemory& memory, bool writes, int16_t left, int16_t right, int32_t* out_left, int32_t* out_right);
private:
    int32_t volume(ReverbRegister which) const { return int16_t(registers_[unsigned(which)]); }
    uint32_t place(int32_t offset) const;
    int16_t turn(SoundMemory& memory, bool writes, unsigned side, int32_t in);   // one sample at half the rate, for one side
    int32_t registers_[unsigned(ReverbRegister::count)] = {};
    uint32_t begin_ = 0, end_ = 0, position_ = 0;
    int16_t in_[2][64] = {}, out_[2][64] = {};         // the resampling filters' memory, by output sample modulo 64
    uint32_t at_ = 0;                                  // output samples since the beginning
};

}  // namespace nue::legacy::spu
