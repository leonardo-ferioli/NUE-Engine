// LC3 (Bluetooth LE Audio) encoder and decoder around liblc3 (Apache-2.0, src/audio/third_party/lc3). One liblc3 state per channel; interleaved 16-bit PCM.
#include "nue/audio_codec.h"

#include "lc3.h"

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <new>
#include <vector>

struct nue_lc3_encoder_s {
    int dt_us, rate, channels, bytes;
    std::vector<void*> mem;
    std::vector<lc3_encoder_t> enc;
    ~nue_lc3_encoder_s() { for (void* m : mem) std::free(m); }
};

struct nue_lc3_decoder_s {
    int dt_us, rate, channels;
    std::vector<void*> mem;
    std::vector<lc3_decoder_t> dec;
    ~nue_lc3_decoder_s() { for (void* m : mem) std::free(m); }
};

static bool lc3_params_ok(uint32_t frame_us, uint32_t rate, uint32_t channels) {
    return (frame_us == 7500 || frame_us == 10000) && (rate == 8000 || rate == 16000 || rate == 24000 || rate == 32000 || rate == 48000) && channels >= 1 && channels <= 8;
}

extern "C" {

NUE_API uint32_t NUE_CALL nue_lc3_frame_samples(uint32_t frame_us, uint32_t rate) {
    if (!lc3_params_ok(frame_us, rate, 1)) return 0;
    const int n = lc3_frame_samples(int(frame_us), int(rate));
    return n > 0 ? uint32_t(n) : 0;
}

NUE_API uint32_t NUE_CALL nue_lc3_frame_bytes(uint32_t frame_us, uint32_t bitrate_per_channel) {
    if (frame_us != 7500 && frame_us != 10000) return 0;
    const int n = lc3_frame_bytes(int(frame_us), int(bitrate_per_channel));
    return n > 0 ? uint32_t(n) : 0;
}

NUE_API uint32_t NUE_CALL nue_lc3_delay_samples(uint32_t frame_us, uint32_t rate) {
    if (!lc3_params_ok(frame_us, rate, 1)) return 0;
    const int n = lc3_delay_samples(int(frame_us), int(rate));
    return n > 0 ? uint32_t(n) : 0;
}

NUE_API nue_result NUE_CALL nue_lc3_encoder_create(uint32_t frame_us, uint32_t rate, uint32_t channels, uint32_t bytes_per_channel, nue_lc3_encoder* out) {
    if (!out || !lc3_params_ok(frame_us, rate, channels) || bytes_per_channel < LC3_MIN_FRAME_BYTES || bytes_per_channel > LC3_MAX_FRAME_BYTES) return NUE_ERR_INVALID_ARGUMENT;
    auto* e = new (std::nothrow) nue_lc3_encoder_s();
    if (!e) return NUE_ERR_OUT_OF_MEMORY;
    e->dt_us = int(frame_us); e->rate = int(rate); e->channels = int(channels); e->bytes = int(bytes_per_channel);
    const unsigned size = lc3_encoder_size(e->dt_us, e->rate);
    for (int c = 0; c < e->channels; ++c) {
        void* m = std::calloc(1, size);
        if (!m) { delete e; return NUE_ERR_OUT_OF_MEMORY; }
        e->mem.push_back(m);
        lc3_encoder_t st = lc3_setup_encoder(e->dt_us, e->rate, e->rate, m);
        if (!st) { delete e; return NUE_ERR_FAILED; }
        e->enc.push_back(st);
    }
    *out = e;
    return NUE_OK;
}

NUE_API void NUE_CALL nue_lc3_encoder_destroy(nue_lc3_encoder e) { delete e; }

NUE_API nue_result NUE_CALL nue_lc3_encode(nue_lc3_encoder e, const int16_t* pcm, uint8_t* out) {
    if (!e || !pcm || !out) return NUE_ERR_INVALID_ARGUMENT;
    for (int c = 0; c < e->channels; ++c)
        if (lc3_encode(e->enc[size_t(c)], LC3_PCM_FORMAT_S16, pcm + c, e->channels, e->bytes, out + size_t(c) * size_t(e->bytes)) != 0) return NUE_ERR_FAILED;
    return NUE_OK;
}

NUE_API nue_result NUE_CALL nue_lc3_decoder_create(uint32_t frame_us, uint32_t rate, uint32_t channels, nue_lc3_decoder* out) {
    if (!out || !lc3_params_ok(frame_us, rate, channels)) return NUE_ERR_INVALID_ARGUMENT;
    auto* d = new (std::nothrow) nue_lc3_decoder_s();
    if (!d) return NUE_ERR_OUT_OF_MEMORY;
    d->dt_us = int(frame_us); d->rate = int(rate); d->channels = int(channels);
    const unsigned size = lc3_decoder_size(d->dt_us, d->rate);
    for (int c = 0; c < d->channels; ++c) {
        void* m = std::calloc(1, size);
        if (!m) { delete d; return NUE_ERR_OUT_OF_MEMORY; }
        d->mem.push_back(m);
        lc3_decoder_t st = lc3_setup_decoder(d->dt_us, d->rate, d->rate, m);
        if (!st) { delete d; return NUE_ERR_FAILED; }
        d->dec.push_back(st);
    }
    *out = d;
    return NUE_OK;
}

NUE_API void NUE_CALL nue_lc3_decoder_destroy(nue_lc3_decoder d) { delete d; }

NUE_API nue_result NUE_CALL nue_lc3_decode(nue_lc3_decoder d, const uint8_t* in, uint32_t bytes_per_channel, int16_t* pcm) {
    if (!d || !pcm) return NUE_ERR_INVALID_ARGUMENT;
    if (in && (bytes_per_channel < LC3_MIN_FRAME_BYTES || bytes_per_channel > LC3_MAX_FRAME_BYTES)) return NUE_ERR_INVALID_ARGUMENT;
    nue_result result = NUE_OK;
    for (int c = 0; c < d->channels; ++c) {
        const int r = lc3_decode(d->dec[size_t(c)], in ? in + size_t(c) * bytes_per_channel : nullptr, int(bytes_per_channel), LC3_PCM_FORMAT_S16, pcm + c, d->channels);
        if (r < 0) return NUE_ERR_INVALID_ARGUMENT;
        if (r > 0) result = NUE_OK_PARTIAL;                       // liblc3 returns 1 when it concealed a lost / damaged frame
    }
    return result;
}

}  // extern "C"
