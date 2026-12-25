// Backend for whole XMA1 / XMA2 sounds (Xbox 360): finds the packets and frames of every stream, joins frames that cross packets, applies the encoder's
// trimming and translates loop points. The frame decoder itself is xma.cpp.
#include "internal.hpp"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <memory>
#include <vector>

namespace nuea {
namespace {

constexpr uint32_t kPacketBits = NUE_XMA_PACKET_BYTES * 8, kPayload = NUE_XMA_PACKET_BYTES - 4;
constexpr uint32_t kFrame = NUE_XMA_FRAME_SAMPLES;

// One mono or stereo stream: its packets inside the data and a cursor that walks its frames.
class XmaStream {
public:
    struct Packet { uint32_t index; uint32_t first_frame; };       // number in the data; frames of the stream that start before it
    struct Frame { const uint8_t* data; size_t size; uint64_t bit; };
    std::vector<Packet> packets;
    uint32_t channels = 0, first_channel = 0;
    uint64_t frames = 0;
    nue_xma_decoder dec = nullptr;

    XmaStream() : joined_(size_t(kPayload) * 3 + 8) {}
    ~XmaStream() { nue_xma_decoder_destroy(dec); }
    XmaStream(const XmaStream&) = delete;
    XmaStream& operator=(const XmaStream&) = delete;

    void rewind(size_t k = 0) { k_ = k; bit_ = 0; }
    // The next frame of the stream; false at the end (or when the source fails). The pointer is valid until the source is read again.
    bool next(ByteSource* src, uint64_t base, Frame& f, uint64_t* where = nullptr) {
        while (k_ < packets.size()) {
            const uint64_t at = base + uint64_t(packets[k_].index) * NUE_XMA_PACKET_BYTES;
            const uint8_t* p = src->fetch(at, NUE_XMA_PACKET_BYTES);
            if (!p) return false;
            if (bit_ == 0) {
                nue_xma_packet h;
                nue_xma_parse_packet(p, &h);
                bit_ = h.first_frame_bit;
                if (bit_ == 0) { ++k_; continue; }
            }
            if (bit_ >= kPacketBits) { ++k_; bit_ = 0; continue; }
            if (where) *where = uint64_t(packets[k_].index) * kPacketBits + bit_;
            uint32_t len = nue_xma_frame_length(p, NUE_XMA_PACKET_BYTES, bit_);
            if (len && bit_ + len <= kPacketBits) {                // whole
                f = {p, NUE_XMA_PACKET_BYTES, bit_};
                const uint32_t last = bit_ + len - 1;
                bit_ = (p[last >> 3] >> (7 - (last & 7))) & 1 ? bit_ + len : kPacketBits;
                return true;
            }
            if (len == 0 && bit_ + NUE_XMA_FRAME_LENGTH_BITS <= kPacketBits) { ++k_; bit_ = 0; continue; }       // end mark
            size_t n = NUE_XMA_PACKET_BYTES - (bit_ >> 3);         // the rest is in the next packets of the stream
            std::memcpy(joined_.data(), p + (bit_ >> 3), n);
            const uint64_t bit = bit_ & 7;
            ++k_; bit_ = 0;
            for (size_t q = k_; q < packets.size() && q < k_ + 2; ++q) {
                p = src->fetch(base + uint64_t(packets[q].index) * NUE_XMA_PACKET_BYTES, NUE_XMA_PACKET_BYTES);
                if (!p) return false;
                std::memcpy(joined_.data() + n, p + 4, kPayload);
                n += kPayload;
                len = nue_xma_frame_length(joined_.data(), n, bit);
                if (len == 0) break;
                if (bit + len <= uint64_t(n) * 8) { f = {joined_.data(), n, bit}; return true; }
            }                                                      // the next packet says itself where its first frame starts
        }
        return false;
    }
    void skip_to_packet_of(uint64_t frame, uint64_t* first) {
        size_t k = 0;
        if (!packets.empty()) {
            auto it = std::upper_bound(packets.begin(), packets.end(), frame, [](uint64_t v, const Packet& p) { return v < p.first_frame; });
            k = size_t(it - packets.begin()) - 1;                  // the first packet has first_frame 0
            while (k > 0 && packets[k].first_frame == frame && packets[k - 1].first_frame == frame) --k;
        }
        *first = packets.empty() ? 0 : packets[k].first_frame;
        rewind(k);
    }
    size_t packet_position() const { return k_; }
private:
    std::vector<uint8_t> joined_;
    size_t k_ = 0;                                                 // packet of the next frame
    uint32_t bit_ = 0;                                             // bit in it; 0 = where its header says
};

class XmaBackend : public Backend {
public:
    XmaBackend(ByteSource* src, const XmaParams& p) : src_(src), base_(p.offset) {
        const uint64_t count = p.size / NUE_XMA_PACKET_BYTES;
        const size_t ns = p.stream_channels.size();
        if (count == 0 || count > 0xffffffffu || ns == 0) return;
        for (const uint8_t c : p.stream_channels) {
            if (c == 0 || c > NUE_XMA_MAX_CHANNELS) return;
            streams_.push_back(std::make_unique<XmaStream>());
            XmaStream& s = *streams_.back();
            s.channels = c; s.first_channel = ch_;
            ch_ += c;
            if (nue_xma_decoder_create(p.sample_rate, c, &s.dec) != NUE_OK) return;
        }
        if (ch_ > NUE_AUDIO_MAX_CHANNELS) return;
        // Which packet belongs to which stream: the first ones in stream order, then each header says how many to jump.
        const uint64_t block = p.block_bytes >= NUE_XMA_PACKET_BYTES * ns ? p.block_bytes / NUE_XMA_PACKET_BYTES : count;
        for (uint64_t start = 0; start < count; start += block)
            for (size_t s = 0; s < ns; ++s)
                for (uint64_t k = start + s; k < std::min(count, start + block);) {
                    const uint8_t* h = src->fetch(base_ + k * NUE_XMA_PACKET_BYTES, 4);
                    if (!h) return;
                    nue_xma_packet info;
                    nue_xma_parse_packet(h, &info);
                    streams_[s]->packets.push_back({uint32_t(k), 0});
                    k += uint64_t(info.skip_packets) + 1;
                }
        uint64_t loop_frame[2] = {~0ull, ~0ull};
        for (auto& sp : streams_) {                                // count the frames; only their length fields are read
            XmaStream& s = *sp;
            XmaStream::Frame f;
            uint64_t where = 0;
            size_t filled = 0;
            while (s.next(src, base_, f, &where)) {
                const uint32_t packet = uint32_t(where / kPacketBits);
                while (filled < s.packets.size() && s.packets[filled].index <= packet) s.packets[filled++].first_frame = uint32_t(s.frames);
                if (&s == streams_[0].get() && p.loop == XmaParams::kBits) {
                    if (where == p.loop_start) loop_frame[0] = s.frames;
                    if (where == p.loop_end) loop_frame[1] = s.frames;
                }
                ++s.frames;
            }
            while (filled < s.packets.size()) s.packets[filled++].first_frame = uint32_t(s.frames);
        }
        total_ = streams_[0]->frames;
        if (total_ == 0) return;
        pcm_.resize(size_t(ch_) * kFrame);
        uint32_t start = 0, end = 0;
        trims(&start, &end);
        skip_ = start + 64;
        const uint64_t raw = total_ * kFrame + NUE_XMA_SUBFRAME_SAMPLES;
        frames_ = raw > uint64_t(start) + end ? raw - start - end : 0;
        if (p.frame_count) frames_ = std::min(frames_, p.frame_count);
        info.struct_size = sizeof(info);
        info.codec = p.codec;
        info.spec.channels = ch_; info.spec.sample_rate = p.sample_rate; info.spec.format = NUE_AUDIO_F32;
        info.frame_count = frames_;
        info.pre_skip_frames = skip_;
        if (frames_) info.bitrate = uint32_t(double(p.size) * 8.0 * p.sample_rate / double(frames_));
        uint64_t ls = p.loop_start, le = p.loop_end;
        bool loop = p.loop != XmaParams::kNone;
        if (p.loop == XmaParams::kBits) {
            loop = loop_frame[0] != ~0ull && loop_frame[1] != ~0ull;
            ls = loop_frame[0] * kFrame + p.skip_subframes * NUE_XMA_SUBFRAME_SAMPLES;
            le = loop_frame[1] * kFrame + (p.end_subframe + 1) * NUE_XMA_SUBFRAME_SAMPLES;
        }
        if (p.loop == XmaParams::kBits || p.loop == XmaParams::kEncoder) {        // encoder positions count from 128 samples after the decoder's trimming point
            const uint32_t shift = start > NUE_XMA_SUBFRAME_SAMPLES ? start - NUE_XMA_SUBFRAME_SAMPLES : 0;
            ls = ls > shift ? ls - shift : 0; le = le > shift ? le - shift : 0;
        }
        le = std::min(le, frames_);
        if (loop && le > ls) { info.has_loop = NUE_TRUE; info.loop_start = ls; info.loop_end = le; }
        ok_ = true;
    }
    bool ok() const { return ok_; }

    uint32_t read(float* out, uint32_t frames, bool* corrupt) override {
        uint32_t done = 0;
        while (done < frames && pos < frames_) {
            const uint64_t at = pos + skip_, f = at / kFrame;
            if (f != cur_ && !load(f, corrupt)) { frames_ = pos; break; }
            const uint32_t in = uint32_t(at % kFrame);
            const uint32_t n = uint32_t(std::min<uint64_t>(std::min(frames - done, kFrame - in), frames_ - pos));
            for (uint32_t c = 0; c < ch_; ++c) {
                const float* s = pcm_.data() + size_t(c) * kFrame + in;
                float* d = out + size_t(done) * ch_ + c;
                for (uint32_t i = 0; i < n; ++i, d += ch_) *d = s[i];
            }
            done += n; pos += n;
        }
        return done;
    }
    bool seek(uint64_t frame) override { pos = std::min(frame, frames_); return true; }

private:
    void trims(uint32_t* start, uint32_t* end) {
        XmaStream& s = *streams_[0];
        XmaStream::Frame f;
        nue_xma_frame fi;
        s.rewind();
        if (s.next(src_, base_, f) && nue_xma_decode_frame_f32(s.dec, f.data, f.size, f.bit, nullptr, &fi) == NUE_OK) *start = fi.trim_start;
        uint64_t k = 0;
        s.skip_to_packet_of(total_ - 1, &k);
        for (; k < total_ && s.next(src_, base_, f); ++k)
            if (k == total_ - 1 && nue_xma_decode_frame_f32(s.dec, f.data, f.size, f.bit, nullptr, &fi) == NUE_OK) *end = fi.trim_end;
        next_ = ~0ull;
    }
    // Decodes codec frame f of every stream into pcm_. A jump decodes the frame before it first: that is all the state a frame depends on.
    bool load(uint64_t f, bool* corrupt) {
        const uint64_t from = f == next_ ? f : f ? f - 1 : 0;
        for (auto& sp : streams_) {
            XmaStream& s = *sp;
            if (f != next_) {
                nue_xma_decoder_reset(s.dec);
                uint64_t k = 0;
                s.skip_to_packet_of(std::min(from, s.frames ? s.frames - 1 : 0), &k);
                XmaStream::Frame skipped;
                for (; k < from && s.next(src_, base_, skipped); ++k) {}
            }
            float* out = pcm_.data() + size_t(s.first_channel) * kFrame;
            for (uint64_t k = from; k <= f; ++k) {
                XmaStream::Frame fr;
                if (k < s.frames && s.next(src_, base_, fr)) {
                    if (nue_xma_decode_frame_f32(s.dec, fr.data, fr.size, fr.bit, out, nullptr) == NUE_ERR_CORRUPT && corrupt) *corrupt = true;
                    continue;
                }
                if (k < s.frames) return false;                    // the source failed
                std::memset(out, 0, size_t(s.channels) * kFrame * sizeof(float));
                if (k == s.frames) {
                    float tail[NUE_XMA_MAX_CHANNELS * NUE_XMA_TAIL_SAMPLES];
                    nue_xma_decoder_tail_f32(s.dec, tail);
                    for (uint32_t c = 0; c < s.channels; ++c) std::memcpy(out + c * kFrame, tail + c * NUE_XMA_TAIL_SAMPLES, NUE_XMA_TAIL_SAMPLES * sizeof(float));
                }
            }
        }
        cur_ = f; next_ = f + 1;
        return true;
    }
    ByteSource* src_;
    uint64_t base_;
    std::vector<std::unique_ptr<XmaStream>> streams_;
    std::vector<float> pcm_;                                       // planar, 512 per channel
    uint32_t ch_ = 0, skip_ = 0;
    uint64_t total_ = 0, frames_ = 0, cur_ = ~0ull, next_ = ~0ull;
    bool ok_ = false;
};

}  // namespace

std::unique_ptr<Backend> open_xma(ByteSource* src, const XmaParams& p) {
    if (p.sample_rate == 0) return nullptr;
    auto b = std::make_unique<XmaBackend>(src, p);
    if (!b->ok()) return nullptr;
    return b;
}

bool xma_params_from_riff(const uint8_t* f, size_t size, XmaParams& p) {
    if (size < 2) return false;
    const uint32_t tag = rd_le16(f);
    if (tag == 0x0166 && size >= 52) {                             // XMA2WAVEFORMATEX
        const uint32_t channels = rd_le16(f + 2), streams = rd_le16(f + 18);
        if (channels == 0 || channels > NUE_AUDIO_MAX_CHANNELS) return false;
        p.codec = NUE_ACODEC_XMA2;
        p.sample_rate = rd_le32(f + 4);
        p.stream_channels.clear();
        for (uint32_t c = 0; c < channels;) {
            const uint32_t n = streams == channels ? 1 : std::min(2u, channels - c);
            p.stream_channels.push_back(uint8_t(n)); c += n;
        }
        p.block_bytes = rd_le32(f + 28);
        const uint32_t start = rd_le32(f + 40), length = rd_le32(f + 44);
        if (length && f[48]) { p.loop = XmaParams::kEncoder; p.loop_start = start; p.loop_end = uint64_t(start) + length; }
        return true;
    }
    if (tag == 0x0165 && size >= 32) {                             // XMAWAVEFORMAT, one record of 20 bytes per stream
        const uint32_t streams = rd_le16(f + 8);
        if (streams == 0 || size < 12 + size_t(streams) * 20) return false;
        p.codec = NUE_ACODEC_XMA1;
        p.stream_channels.clear();
        for (uint32_t s = 0; s < streams; ++s) p.stream_channels.push_back(f[12 + s * 20 + 17]);
        const uint8_t* s0 = f + 12;
        p.sample_rate = rd_le32(s0 + 4);
        if (f[10] && rd_le32(s0 + 12)) {
            p.loop = XmaParams::kBits; p.loop_start = rd_le32(s0 + 8); p.loop_end = rd_le32(s0 + 12);
            p.skip_subframes = s0[16] & 15; p.end_subframe = s0[16] >> 4;
        }
        return true;
    }
    return false;
}

bool xma_params_from_xma2_chunk(const uint8_t* c, size_t size, XmaParams& p) {
    if (size < 32) return false;
    const uint32_t version = c[0], streams = c[1], at = version == 3 ? 32 : 40;
    if ((version != 3 && version != 4) || streams == 0 || size < at + size_t(streams) * 4) return false;
    p.codec = NUE_ACODEC_XMA2;
    p.sample_rate = rd_be32(c + 12);
    p.block_bytes = rd_be32(c + (version == 3 ? 16 : 24));
    p.stream_channels.clear();
    for (uint32_t s = 0; s < streams; ++s) p.stream_channels.push_back(c[at + s * 4]);
    if (c[3] && rd_be32(c + 8) > rd_be32(c + 4)) { p.loop = XmaParams::kEncoder; p.loop_start = rd_be32(c + 4); p.loop_end = rd_be32(c + 8); }
    return true;
}

}  // namespace nuea
