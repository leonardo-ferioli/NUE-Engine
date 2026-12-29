// The sound of one block: everything that lasts from one frame to the next is here.
#pragma once
#include "block.hpp"
#include "dequantise.hpp"
#include "filter_bank.hpp"
#include "tone_synthesis.hpp"
#include <array>

namespace nue::legacy::atrac::plus {

class BlockSynthesis {
public:
    // `before` is the block of the frame before, or an empty one. Writes 2048 samples of each of the block's channels.
    void run(const Block& now, const Block& before, std::array<Lines, 2>& out);
    void reset() { *this = {}; }

private:
    struct Channel {
        Lines tail{};                                   // the half of each band that waits for the next frame
        std::array<Envelope, kBands> envelope{};        // of the sines of the frame before
        BandJoiner joiner;
    };
    std::array<Channel, 2> channel_{};
};

}  // namespace nue::legacy::atrac::plus
