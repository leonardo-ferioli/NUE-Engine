// A frame of ATRAC3: one unit for each channel. Separate channels have equal parts of the frame. In joint stereo the second unit is written from the end of the frame backwards, byte by
// byte, so that the two share the room between them.
#include "frame.hpp"
#include "../common/transform.hpp"
#include "band_joiner.hpp"
#include "joint_stereo.hpp"
#include "sound_unit.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <vector>

namespace nue::legacy::atrac::three {
namespace {
constexpr uint8_t kFiller = 0xF8;                       // bytes between the two units

class ThreeDecoder final : public Decoder {
public:
    explicit ThreeDecoder(const Stream& stream) : stream_(stream), channel_(stream.channels) {}

    bool decode(std::span<const uint8_t> frame, std::span<float> out) override {
        std::fill(out.begin(), out.end(), 0.0f);
        const uint32_t channels = stream_.channels;
        if (out.size() < size_t{kLines} * channels) return false;
        if (stream_.frame_bytes != 0) {
            if (frame.size() < stream_.frame_bytes) return damaged();
            frame = frame.first(stream_.frame_bytes);
        }
        if (!(joint() ? read_joint(frame) : read_apart(frame))) return damaged();

        std::array<std::array<float, kLines>, 2> bands;
        for (uint32_t ch = 0; ch < channels; ++ch) channel_[ch].to_time(turn_, bands[ch].data());
        if (joint()) stereo_.run(bands[0].data(), bands[1].data());
        for (uint32_t ch = 0; ch < channels; ++ch) {
            std::array<float, kLines> samples;
            channel_[ch].joiner.run(bands[ch].data(), samples.data());
            for (uint32_t i = 0; i < kLines; ++i) out[size_t{i} * channels + ch] = samples[i];
        }
        turn_ = 1 - turn_;
        return true;
    }

    void reset() override {
        for (Channel& channel : channel_) channel = {};
        stereo_.reset();
        turn_ = 0;
    }

private:
    struct Channel {
        std::array<SoundUnit, 2> unit{};                // this frame's and the one before's, taking turns
        std::array<float, kLines> tail{};               // the half of each band that waits for the next frame
        BandJoiner joiner;

        void to_time(uint32_t turn, float* bands) {
            const SoundUnit &now = unit[turn], &before = unit[1 - turn];
            for (uint32_t band = 0; band < kBands; ++band) {
                std::array<float, 2 * kBandLines> windowed{};
                if (band < now.bands) band_to_time(&now.line[band * kBandLines], band % 2 != 0, windowed.data());
                overlap(kGainAtrac3, before.gain[band], now.gain[band], windowed.data(), &tail[band * kBandLines], &bands[band * kBandLines], kBandLines);
            }
        }
    };

    bool joint() const { return stream_.joint_stereo && stream_.channels == 2; }

    bool damaged() {                                    // what waits for the next frame fits the lost one only; how the channels are mixed goes on
        for (Channel& channel : channel_) channel = {};
        stereo_.lost_frame();
        return false;
    }

    bool read_apart(std::span<const uint8_t> frame) {
        const size_t part = frame.size() / stream_.channels;
        for (uint32_t ch = 0; ch < stream_.channels; ++ch) {
            BitReader in(frame.subspan(ch * part, part));
            if (!read_sound_unit(in, 6, 0x28, channel_[ch].unit[turn_]) || in.overrun()) return false;
        }
        return true;
    }

    bool read_joint(std::span<const uint8_t> frame) {
        BitReader in(frame);
        if (!read_sound_unit(in, 6, 0x28, channel_[0].unit[turn_]) || in.overrun()) return false;

        backwards_.assign(frame.rbegin(), frame.rend());
        const auto begin = std::find_if(backwards_.begin(), backwards_.end(), [](uint8_t byte) { return byte != kFiller; });
        BitReader second(std::span<const uint8_t>(backwards_).subspan(static_cast<size_t>(begin - backwards_.begin())));
        JointStereo stereo = stereo_;
        stereo.read(second);
        if (!read_sound_unit(second, 2, 3, channel_[1].unit[turn_]) || second.overrun()) return false;
        stereo_ = stereo;
        return true;
    }

    Stream stream_;
    std::vector<Channel> channel_;
    JointStereo stereo_;
    std::vector<uint8_t> backwards_;
    uint32_t turn_ = 0;
};
}  // namespace

void band_to_time(const float* lines, bool odd_band, float* out) {
    // The encoder's window is half of 1 + a sine; this one is what makes the two together overlap to one.
    static const std::array<float, kBandLines> window = [] {
        std::array<float, kBandLines> table{};
        for (uint32_t i = 0; i < kBandLines; ++i) {
            const double sine = std::sin(((i + 0.5) / kBandLines - 0.5) * std::numbers::pi);
            table[i] = static_cast<float>((1.0 + sine) / (1.0 + sine * sine) / -32768.0);
        }
        return table;
    }();
    std::array<float, kBandLines> turned;
    if (odd_band) {                                                             // every split into two bands turns the upper one upside down
        std::reverse_copy(lines, lines + kBandLines, turned.begin());
        lines = turned.data();
    }
    CosineTransform::of(kBandLines).inverse_mdct(lines, out);
    for (uint32_t i = 0; i < kBandLines; ++i) {
        out[i] *= window[i];
        out[kBandLines + i] *= window[kBandLines - 1 - i];
    }
}

std::unique_ptr<Decoder> make_decoder(const Stream& stream) { return std::make_unique<ThreeDecoder>(stream); }

}  // namespace nue::legacy::atrac::three
