// A frame of ATRAC3plus: a zero bit, then its blocks, each after two bits that say what it is. Which blocks there are follows from the number of channels.
#include "frame.hpp"
#include "synthesis.hpp"
#include <algorithm>
#include <array>
#include <vector>

namespace nue::legacy::atrac::plus {
namespace {
enum : uint32_t { kMono, kPair, kExtension, kEnd };     // the two bits before a block

struct Layout {
    uint32_t blocks;
    std::array<uint8_t, 5> kind;                        // of each block
    std::array<uint8_t, 8> place;                       // where each channel, as they come, stands in the output
};
// The output is in the order of WAVE files: front left, front right, centre, low frequencies, back left, back right, then back centre or the sides.
const Layout* layout(uint32_t channels) {
    static constexpr std::array<Layout, 9> all = {{
        {0, {}, {}},
        {1, {kMono}, {0}},
        {1, {kPair}, {0, 1}},
        {2, {kPair, kMono}, {0, 1, 2}},
        {3, {kPair, kMono, kMono}, {0, 1, 2, 3}},       // the fourth is the back centre
        {0, {}, {}},
        {4, {kPair, kMono, kPair, kMono}, {0, 1, 2, 4, 5, 3}},
        {5, {kPair, kMono, kPair, kMono, kMono}, {0, 1, 2, 4, 5, 6, 3}},
        {5, {kPair, kMono, kPair, kPair, kMono}, {0, 1, 2, 4, 5, 6, 7, 3}},
    }};
    return channels < all.size() && all[channels].blocks != 0 ? &all[channels] : nullptr;
}

class PlusDecoder final : public Decoder {
public:
    explicit PlusDecoder(const Stream& stream) : stream_(stream), layout_(*layout(stream.channels)), state_(layout_.blocks) {}

    bool decode(std::span<const uint8_t> frame, std::span<float> out) override {
        std::fill(out.begin(), out.end(), 0.0f);
        if (out.size() < size_t{kLines} * stream_.channels) return false;
        if (stream_.frame_bytes != 0) {
            if (frame.size() < stream_.frame_bytes) return damaged();
            frame = frame.first(stream_.frame_bytes);
        }
        // All of the frame is read before any of it sounds: half a damaged frame would be a loud noise.
        if (!read(frame)) return damaged();
        uint32_t channel = 0;
        for (State& state : state_) {
            const Block &now = state.block[turn_], &before = state.block[1 - turn_];
            state.synthesis.run(now, before, samples_);
            for (uint32_t ch = 0; ch < now.channels; ++ch, ++channel) {
                float* to = out.data() + layout_.place[channel];
                for (uint32_t i = 0; i < kLines; ++i) to[size_t{i} * stream_.channels] = samples_[ch][i];
            }
        }
        turn_ = 1 - turn_;
        return true;
    }

    void reset() override {
        for (State& state : state_) state = {};
        turn_ = 0;
    }

private:
    struct State {
        std::array<Block, 2> block{};                   // this frame's and the one before's, taking turns
        BlockSynthesis synthesis;
    };

    bool damaged() {                                    // what waits for the next frame fits the lost one only
        reset();
        return false;
    }

    bool read(std::span<const uint8_t> frame) {
        BitReader in(frame);
        if (in.flag()) return false;
        uint32_t done = 0;
        while (in.left() >= 2) {
            const uint32_t kind = in.take(2);
            if (kind == kEnd) break;
            if (kind == kExtension && done == layout_.blocks) break;            // more about channels that are complete already; what it says is not known
            if (kind == kExtension || done == layout_.blocks || kind != layout_.kind[done]) return false;
            Block& block = state_[done].block[turn_];
            block.channels = kind == kPair ? 2 : 1;
            if (!read_block(in, block)) return false;
            ++done;
        }
        return done == layout_.blocks && !in.overrun();
    }

    Stream stream_;
    const Layout& layout_;
    std::vector<State> state_;
    std::array<Lines, 2> samples_{};
    uint32_t turn_ = 0;
};
}  // namespace

bool supports(uint32_t channels) { return layout(channels) != nullptr; }
std::unique_ptr<Decoder> make_decoder(const Stream& stream) { return std::make_unique<PlusDecoder>(stream); }

}  // namespace nue::legacy::atrac::plus
