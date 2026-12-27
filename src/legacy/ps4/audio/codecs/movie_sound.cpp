// The AAC decoder offered to the movie player (nue_legacy/ps4/bridge/sound_decoder.hpp).
#include "codecs/codec.hpp"
#include "module.hpp"

#include "nue_legacy/ps4/bridge/sound_decoder.hpp"

#include <algorithm>

namespace nue::legacy::ps4::audio {
namespace {

class MovieSound final : public SoundDecoder {
public:
    explicit MovieSound(std::unique_ptr<Decoder> decoder) : decoder_(std::move(decoder)) {}
    bool decode(std::span<const uint8_t> unit, std::vector<float>& out, uint32_t& channels, uint32_t& rate) override {
        const StreamFormat before = decoder_->format();        // zeros until the first unit is decoded: room for the largest there is
        out.resize(size_t(std::max(before.frame_samples, 2048u)) * std::max(before.channels, 8u));
        uint32_t consumed = 0, written = 0;
        if (!decoder_->decode(unit, out, consumed, written)) { out.clear(); return false; }
        const StreamFormat f = decoder_->format();
        channels = f.channels;
        rate = f.rate;
        out.resize(size_t(written) * f.channels);
        return true;
    }
    void reset() override { decoder_->reset(); }

private:
    std::unique_ptr<Decoder> decoder_;
};

}  // namespace

void offer_movie_sound() {
    set_sound_decoder([](std::span<const uint8_t> configuration) -> std::unique_ptr<SoundDecoder> {
        auto decoder = create_decoder(Codec::Aac, configuration);
        if (!decoder) return nullptr;
        return std::make_unique<MovieSound>(std::move(decoder));
    });
}

}  // namespace nue::legacy::ps4::audio
