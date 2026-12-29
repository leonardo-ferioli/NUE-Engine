// Whole streams of ATRAC3plus from sound.
#pragma once
#include "plus_encoder.hpp"
#include "plus_writer.hpp"
#include <memory>
#include <vector>

namespace atrac_test {

struct Frames { std::vector<std::vector<uint8_t>> frame; bool right = true; };

// `sounds` in the order of the bitstream; `blocks`: how many channels each block has. `shape(frame, channel, own)` may set gain curves and windows before the lines are made.
template <typename Shape>
Frames plus_frames(const std::vector<Sound>& sounds, const std::vector<uint32_t>& blocks, size_t count, Shape&& shape) {
    std::vector<PlusBands> bands;
    for (const Sound& sound : sounds) bands.push_back(split_bands(sound));
    std::vector<std::unique_ptr<plus::Block>> before(blocks.size()), now(blocks.size());
    for (size_t i = 0; i < blocks.size(); ++i) before[i] = empty_block(blocks[i], 32);
    Frames out;
    for (size_t frame = 0; frame < count; ++frame) {
        FrameWriter writer;
        size_t channel = 0;
        for (size_t i = 0; i < blocks.size(); ++i) {
            now[i] = empty_block(blocks[i], 32);
            for (uint32_t ch = 0; ch < blocks[i]; ++ch, ++channel) {
                shape(frame, channel, now[i]->channel[ch]);
                encode(bands[channel], frame, before[i]->channel[ch], now[i]->channel[ch]);
            }
            settle(*now[i]);
            out.right &= writer.add(*now[i]);
        }
        out.frame.push_back(writer.done());
        before.swap(now);
    }
    return out;
}
inline Frames plus_frames(const std::vector<Sound>& sounds, const std::vector<uint32_t>& blocks, size_t count) {
    return plus_frames(sounds, blocks, count, [](size_t, size_t, plus::Channel&) {});
}
inline size_t longest(const std::vector<std::vector<uint8_t>>& frames) {
    size_t out = 0;
    for (const auto& frame : frames) out = std::max(out, frame.size());
    return out;
}

inline std::unique_ptr<nue::legacy::atrac::Decoder> plus_decoder(uint32_t channels, uint32_t frame_bytes = 0) {
    nue::legacy::atrac::Stream stream;
    stream.channels = channels;
    stream.frame_bytes = frame_bytes;
    return nue::legacy::atrac::Decoder::create(stream);
}

}  // namespace atrac_test
