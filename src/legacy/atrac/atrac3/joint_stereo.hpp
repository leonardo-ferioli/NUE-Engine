// Joint stereo of ATRAC3: the two units of a frame are not left and right but a sum and a difference, or one side and what the other adds, for each band as the encoder saw fit.
#pragma once
#include "../common/bit_reader.hpp"
#include "sound_unit.hpp"
#include <array>
#include <cstdint>

namespace nue::legacy::atrac::three {

class JointStereo {
public:
    void read(BitReader& in);                           // what a frame says counts for the samples of the next one
    // The band samples of both units, one band after another, become those of left and right.
    void run(float* one, float* two) const;
    void lost_frame() { before_ = now_, now_ = next_; } // a frame that could not be read: the last one that could still counts
    void reset() { *this = {}; }

private:
    struct Mix {
        std::array<uint8_t, kBands> matrix{3, 3, 3, 3};
        uint8_t weight = 7;                             // sevenths of the loudness of one side; 7: both as they are
        bool other_side = false;
    };
    Mix before_, now_, next_;
};

}  // namespace nue::legacy::atrac::three
