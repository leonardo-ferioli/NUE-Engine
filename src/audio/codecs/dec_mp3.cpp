// MP3 through minimp3 (CC0, src/audio/third_party/minimp3). The file is held in memory (the compressed data); the decoder indexes it once for sample exact seeking.
// minimp3_ex removes the encoder delay and padding when the file carries a Xing / LAME tag, so gapless loops work for tagged files.
#include "internal.hpp"

#include <cstdint>
#include <cstring>
#include <memory>
#include <vector>

#define MINIMP3_FLOAT_OUTPUT                      // must match minimp3_impl.c: the sample type is part of the structures
extern "C" {
#include "minimp3_ex.h"
}

namespace nuea {
namespace {

class Mp3Backend : public Backend {
public:
    ~Mp3Backend() override { if (open_) mp3dec_ex_close(&dec_); }
    bool init(ByteSource* src) {
        data_ = src->all(store_);
        if (!data_ || src->size() == 0) return false;
        std::memset(&dec_, 0, sizeof(dec_));
        if (mp3dec_ex_open_buf(&dec_, data_, size_t(src->size()), MP3D_SEEK_TO_SAMPLE) != 0) return false;
        open_ = true;
        const int ch = dec_.info.channels;
        if (ch < 1 || ch > 2 || dec_.info.hz < 8000 || dec_.samples == 0) return false;
        ch_ = uint32_t(ch);
        info.codec = NUE_ACODEC_MP3;
        info.spec.format = NUE_AUDIO_F32;
        info.spec.channels = ch_;
        info.spec.sample_rate = uint32_t(dec_.info.hz);
        info.frame_count = uint64_t(dec_.samples) / ch_;
        info.bitrate = uint32_t(dec_.info.bitrate_kbps) * 1000u;
        return true;
    }
    uint32_t read(float* out, uint32_t frames, bool* corrupt) override {
        const size_t got = mp3dec_ex_read(&dec_, out, size_t(frames) * ch_);
        if (got == 0 && dec_.last_error && corrupt) *corrupt = true;
        pos += got / ch_;
        return uint32_t(got / ch_);
    }
    bool seek(uint64_t frame) override {
        if (mp3dec_ex_seek(&dec_, frame * ch_) != 0) return false;
        pos = frame;
        return true;
    }
private:
    std::vector<uint8_t> store_;
    const uint8_t* data_ = nullptr;
    mp3dec_ex_t dec_;
    bool open_ = false;
    uint32_t ch_ = 0;
};

}  // namespace

std::unique_ptr<Backend> open_mp3(ByteSource* src) {
    auto b = std::make_unique<Mp3Backend>();
    if (!b->init(src)) return nullptr;
    return b;
}

}  // namespace nuea
