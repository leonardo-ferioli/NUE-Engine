// From the channels of a console's sound to those of the mixer, and the levels of both sides on the way.
//
//   1  one sound that both sides hear                    4  front pair, back pair
//   2  front pair                                        6  front pair, centre, low, back pair
//                                                        8  the same, and the side pair
//
// A channel that the other layout has as well stays as it is. One that it does not have goes at -3 dB where it is nearest: the centre to both front speakers, back and side
// into each other or into the front; the low one is left out. Six and more channels in two are halved, as NUE's mixer does it, so that a loud scene does not clip.
#pragma once
#include <cstdint>

namespace nue::legacy::host_sound {

inline constexpr uint32_t kMostChannels = 8;

class Fold {
public:
    Fold(uint32_t from, uint32_t to);                       // `to` may be any number of speakers in the order above
    // What has a side is as loud as that side. What has none follows the side of the speaker it goes to, and between the two it has half of each.
    void frame(const float* in, float* out, float left, float right) const;
private:
    const uint32_t from_, to_;
    float left_[kMostChannels][kMostChannels] = {}, right_[kMostChannels][kMostChannels] = {};       // [to][from]
};

}  // namespace nue::legacy::host_sound
