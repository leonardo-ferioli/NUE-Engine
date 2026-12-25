// WMA 1 / WMA 2 in ASF files (.wma, .asf) for nue_adec: ASF reader and backend. The frames are decoded by wma.cpp.
//
// ASF: a header object with a list of objects, then a data object: packets of one fixed size, each with one or more payloads. A payload is a "media object" (for
// WMA one block of nBlockAlign bytes, or a few) or a piece of one. A media object carries its time in milliseconds, which is precise enough to know the number of
// the frame: so the length of the song and any seek need a few packets, not a pass over the file. Files whose times do not work out are scanned once when opened.
#include "internal.hpp"
#include "wma.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <memory>
#include <vector>

namespace nuea {
namespace {

// ------------------------------------------------------------------------------------------------------------------------- ASF

using Guid = uint8_t[16];
constexpr Guid kHeader = {0x30, 0x26, 0xB2, 0x75, 0x8E, 0x66, 0xCF, 0x11, 0xA6, 0xD9, 0x00, 0xAA, 0x00, 0x62, 0xCE, 0x6C};
constexpr Guid kData = {0x36, 0x26, 0xB2, 0x75, 0x8E, 0x66, 0xCF, 0x11, 0xA6, 0xD9, 0x00, 0xAA, 0x00, 0x62, 0xCE, 0x6C};
constexpr Guid kFile = {0xA1, 0xDC, 0xAB, 0x8C, 0x47, 0xA9, 0xCF, 0x11, 0x8E, 0xE4, 0x00, 0xC0, 0x0C, 0x20, 0x53, 0x65};
constexpr Guid kStream = {0x91, 0x07, 0xDC, 0xB7, 0xB7, 0xA9, 0xCF, 0x11, 0x8E, 0xE6, 0x00, 0xC0, 0x0C, 0x20, 0x53, 0x65};
constexpr Guid kAudio = {0x40, 0x9E, 0x69, 0xF8, 0x4D, 0x5B, 0xCF, 0x11, 0xA8, 0xFD, 0x00, 0x80, 0x5F, 0x5C, 0x44, 0x2B};
constexpr Guid kSpread = {0x50, 0xCD, 0xC3, 0xBF, 0x8F, 0x61, 0xCF, 0x11, 0x8B, 0xB2, 0x00, 0xAA, 0x00, 0xB4, 0xE2, 0x20};
constexpr Guid kEncrypted = {0xFB, 0xB3, 0x11, 0x22, 0x23, 0xBD, 0xD2, 0x11, 0xB4, 0xB7, 0x00, 0xA0, 0xC9, 0x55, 0xFC, 0x6E};
constexpr Guid kEncryptedEx = {0x14, 0xE6, 0x8A, 0x29, 0x22, 0x26, 0x17, 0x4C, 0xB9, 0x35, 0xDA, 0xE0, 0x7E, 0xE9, 0x28, 0x9C};
inline bool is(const uint8_t* p, const Guid& g) { return !std::memcmp(p, g, 16); }
inline uint64_t rd_le64(const uint8_t* p) { return rd_le32(p) | (uint64_t(rd_le32(p + 4)) << 32); }

class AsfReader {
public:
    static constexpr uint32_t kMaxPacket = 65536, kMaxObject = 65536, kMaxPayloads = 256;
    struct Object { const uint8_t* data; uint32_t size, time, packet; };       // time in ms; packet: where it begins

    WmaFormat format;
    uint32_t packets = 0;
    uint32_t lost = 0;                                             // damaged or missing objects seen by next()

    bool open(ByteSource* src) {
        src_ = src;
        uint8_t h[30];
        if (src->read(0, h, sizeof(h)) != sizeof(h) || !is(h, kHeader)) return false;
        const uint64_t header = rd_le64(h + 16);
        if (header < 30 || header > src->size()) return false;
        bool found = false;
        for (uint64_t at = 30; at + 24 <= header;) {
            uint8_t o[24 + 80];
            const size_t got = src->read(at, o, size_t(std::min<uint64_t>(sizeof(o), header - at)));
            if (got < 24) return false;
            const uint64_t size = rd_le64(o + 16);
            if (size < 24 || size > header - at) return false;
            if (is(o, kEncrypted) || is(o, kEncryptedEx)) return false;
            if (is(o, kFile) && got >= 104) {
                packet_size_ = rd_le32(o + 92);
                if (packet_size_ != rd_le32(o + 96)) return false;
            } else if (is(o, kStream) && !found && got >= 78 && is(o + 24, kAudio)) found = stream(at, size, o);
            at += size;
        }
        if (!found || packet_size_ < 32 || packet_size_ > kMaxPacket) return false;
        uint8_t d[50];
        if (src->read(header, d, sizeof(d)) != sizeof(d) || !is(d, kData)) return false;
        data_ = header + 50;
        const uint64_t declared = rd_le64(d + 40), present = (src->size() - data_) / packet_size_;
        packets = uint32_t(std::min<uint64_t>(declared ? std::min(declared, present) : present, 0x7FFFFFFF));
        object_.resize(kMaxObject);
        if (span_ > 1) spread_.resize(kMaxObject);
        payloads_.resize(kMaxPayloads);
        return packets != 0;
    }

    void position(uint32_t packet) { packet_ = packet; count_ = at_ = 0; filled_ = 0; joining_ = true; }

    // The next whole media object of the stream. The data stays valid until the next call.
    bool next(Object& out) {
        for (;;) {
            while (at_ < count_) {
                const Payload p = payloads_[at_++];
                if (p.offset == 0) {
                    if (filled_) ++lost;
                    filled_ = 0; joining_ = false;
                    if (p.object_size == 0 || p.object_size > kMaxObject || p.size > p.object_size) { ++lost; continue; }
                    size_ = p.object_size; number_ = p.number; time_ = p.time; begin_ = packet_ - 1;
                } else if (joining_) continue;                     // the rest of an object that began before position()
                else if (!filled_ || p.offset != filled_ || p.number != number_ || p.size > size_ - filled_) { lost += filled_ != 0; filled_ = 0; continue; }
                // the packet may have left the window of the source while its objects were used
                const uint8_t* s = src_->fetch(data_ + uint64_t(packet_ - 1) * packet_size_, packet_size_);
                if (!s) return false;
                std::memcpy(object_.data() + filled_, s + p.at, p.size);
                filled_ += p.size;
                if (filled_ < size_) continue;
                filled_ = 0;
                out = {unspread(), size_, time_, begin_};
                return true;
            }
            if (packet_ >= packets) { lost += filled_ != 0; filled_ = 0; return false; }
            const uint8_t* s = src_->fetch(data_ + uint64_t(packet_) * packet_size_, packet_size_);
            if (!s) return false;
            ++packet_;
            at_ = count_ = 0;
            if (!parse(s)) { count_ = 0; ++lost; }
        }
    }

private:
    struct Payload { uint32_t offset, object_size, time, at, size; uint8_t number; };

    bool stream(uint64_t at, uint64_t size, const uint8_t* o) {
        const uint32_t type = rd_le32(o + 64), ec = rd_le32(o + 68);
        uint8_t w[64], e[8];
        if (type < 18 || uint64_t(78) + type + ec > size) return false;
        const uint32_t n = std::min<uint32_t>(type, sizeof(w));
        if (src_->read(at + 78, w, n) != n || !format.parse(w, n)) return false;
        number_wanted_ = o[72] & 0x7F;
        if (is(o + 40, kSpread) && ec >= 5 && src_->read(at + 78 + type, e, 5) == 5) {
            span_ = e[0]; spread_packet_ = rd_le16(e + 1); spread_chunk_ = rd_le16(e + 3);
            if (span_ < 2 || spread_chunk_ == 0 || spread_packet_ % spread_chunk_ || spread_packet_ / spread_chunk_ < 2) span_ = 1;
        }
        return true;
    }

    // Field of 0, 1, 2 or 4 bytes, by a two bit code.
    static bool field(const uint8_t* s, uint32_t end, uint32_t& at, uint32_t code, uint32_t& v) {
        const uint32_t n = (1u << (code & 3)) >> 1;
        if (at + n > end) return false;
        v = n == 0 ? 0 : n == 1 ? s[at] : n == 2 ? rd_le16(s + at) : rd_le32(s + at);
        at += n;
        return true;
    }

    bool parse(const uint8_t* s) {
        uint32_t end = packet_size_, at = 0, length, unused, padding;
        if (s[0] & 0x80) at = 1 + (s[0] & 15);                     // error correction data
        const uint32_t types = s[at], fields = s[at + 1];
        at += 2;
        if (!field(s, end, at, types >> 5, length) || !field(s, end, at, types >> 1, unused) || !field(s, end, at, types >> 3, padding)) return false;
        at += 6;                                                   // send time, duration
        if (length && length < end) end = length;
        if (at >= end || padding >= end - at) return false;
        end -= padding;
        uint32_t many = 1, size_type = 0;
        if (types & 1) { many = s[at] & 63; size_type = s[at] >> 6; ++at; }
        for (; many; --many) {
            uint32_t number, offset, replicated, size;
            if (at >= end) return false;
            const uint32_t stream = s[at++] & 0x7F;
            if (!field(s, end, at, fields >> 4, number) || !field(s, end, at, fields >> 2, offset) || !field(s, end, at, fields, replicated)) return false;
            if (replicated > end - at) return false;
            const uint8_t* extra = s + at;
            at += replicated;
            if (types & 1) { if (!field(s, end, at, size_type, size)) return false; }
            else size = end - at;
            if (size > end - at) return false;
            const bool mine = stream == number_wanted_;
            if (replicated == 1) {                                 // several small whole objects: the offset is the time of the first one
                for (uint32_t p = at, i = 0; mine && p < at + size; ++i) {
                    const uint32_t n = s[p++];
                    if (n > at + size - p || count_ == kMaxPayloads) return false;
                    payloads_[count_++] = {0, n, offset + i * extra[0], p, n, uint8_t(number + i)};
                    p += n;
                }
            } else if (mine && size && count_ < kMaxPayloads) {
                const bool info = replicated >= 8;
                payloads_[count_++] = {offset, info ? rd_le32(extra) : size, info ? rd_le32(extra + 4) : 0, at, size, uint8_t(number)};
            }
            at += size;
        }
        return true;
    }

    // Audio spread: the chunks of `span` virtual packets are interleaved.
    const uint8_t* unspread() {
        if (span_ <= 1 || size_ != span_ * spread_packet_) return object_.data();
        const uint32_t per = spread_packet_ / spread_chunk_, n = size_ / spread_chunk_;
        for (uint32_t i = 0; i < n; ++i) std::memcpy(&spread_[i * spread_chunk_], &object_[(i / span_ + (i % span_) * per) * spread_chunk_], spread_chunk_);
        return spread_.data();
    }

    ByteSource* src_ = nullptr;
    uint64_t data_ = 0;
    uint32_t packet_size_ = 0, number_wanted_ = 0, span_ = 1, spread_packet_ = 0, spread_chunk_ = 0;
    std::vector<uint8_t> object_, spread_;
    std::vector<Payload> payloads_;
    uint32_t packet_ = 0, count_ = 0, at_ = 0;                     // next packet, payloads of the one before it
    uint32_t filled_ = 0, size_ = 0, time_ = 0, begin_ = 0;        // object being put together
    uint8_t number_ = 0;
    bool joining_ = true;
};

// ------------------------------------------------------------------------------------------------------------------------- backend

// Frames are counted as the decoder delivers them: number 0 is the first one, and one more than the file has comes out at the end (the tail). The first two are the
// codec's delay and are left out, so the sound begins with number 2.
constexpr uint32_t kDelayFrames = 2;

class WmaBackend final : public Backend {
public:
    bool init(ByteSource* src) {
        if (!asf_.open(src)) return false;
        dec_ = WmaDecoder::create(asf_.format);
        if (!dec_) return false;
        const WmaFormat& f = asf_.format;
        n_ = dec_->frame_samples(); ch_ = f.channels;
        pcm_.resize(size_t(n_) * ch_);
        if (!measure() || total_ == 0) return false;
        info.codec = f.version == 1 ? NUE_ACODEC_WMA1 : NUE_ACODEC_WMA2;
        info.spec.format = NUE_AUDIO_F32;
        info.spec.channels = ch_;
        info.spec.sample_rate = f.sample_rate;
        info.bitrate = f.bytes_per_second * 8;
        info.frame_count = total_ + 1 > kDelayFrames ? (total_ + 1 - kDelayFrames) * n_ : 0;
        rewind();
        return true;
    }

    uint32_t read(float* out, uint32_t frames, bool* corrupt) override {
        uint32_t done = 0;
        while (done < frames && pos < info.frame_count) {
            if (!load(pos / n_ + kDelayFrames, corrupt)) break;
            const uint32_t in = uint32_t(pos % n_), n = uint32_t(std::min<uint64_t>(std::min(frames - done, n_ - in), info.frame_count - pos));
            const float* l = pcm_.data() + in;
            float* d = out + size_t(done) * ch_;
            if (ch_ == 2) { const float* r = l + n_; for (uint32_t i = 0; i < n; ++i) { d[2 * i] = l[i]; d[2 * i + 1] = r[i]; } }
            else std::memcpy(d, l, n * sizeof(float));
            done += n; pos += n;
        }
        return done;
    }
    bool seek(uint64_t frame) override { pos = std::min(frame, info.frame_count); return true; }

private:
    static constexpr uint64_t kNone = ~0ull;

    uint32_t frames_in(const AsfReader::Object& o, bool first) const {
        uint32_t n = 0;
        for (uint32_t at = 0; at + asf_.format.block_bytes <= o.size; at += asf_.format.block_bytes) n += dec_->frames_in(o.data + at, first && at == 0);
        return n;
    }
    // Number of the first frame that ends in the object, by its time. With a bit reservoir the time is that of the first piece of sound that begins in the object:
    // somewhere in the frame before.
    uint64_t number_by_time(uint32_t time) const {
        const double x = (double(time) - double(time0_)) * asf_.format.sample_rate / (1000.0 * n_);
        return x <= 0 ? 0 : uint64_t(x + ((asf_.format.flags & 2) ? 1.05 : 0.5));
    }
    // The first object at or after packet p that ends a frame, and its number.
    bool find(uint32_t p, AsfReader::Object& o, uint64_t& number) {
        asf_.position(p);
        do { if (!asf_.next(o)) return false; } while (o.packet != 0 && frames_in(o, false) == 0);
        number = p == 0 ? 0 : index_.empty() ? number_by_time(o.time) : index_[o.packet];
        return true;
    }

    // Counts the frames of the file.
    bool measure() {
        AsfReader::Object o;
        asf_.position(0);
        asf_.lost = 0;
        uint64_t count = 0;
        bool good = true;
        for (uint32_t i = 0; i < 12 && asf_.next(o); ++i) {
            const uint32_t n = frames_in(o, i == 0);
            if (i == 0) time0_ = o.time;
            else if (asf_.lost) { asf_.lost = 0; if (n) count = std::max(count, number_by_time(o.time)); }        // a damaged packet: go on from the time
            else if (n && number_by_time(o.time) != count) good = false;
            count += n;
        }
        if (count == 0) return false;
        for (uint32_t p = asf_.packets; good && p--;) {            // the last packet with an object that ends a frame
            uint64_t number;
            if (!find(p, o, number)) { if (asf_.packets - p > 64) good = false; continue; }
            total_ = number + frames_in(o, o.packet == 0);
            while (asf_.next(o)) total_ += frames_in(o, false);
            good = total_ >= count || asf_.packets > 12;
            break;
        }
        if (good) return true;
        index_.assign(asf_.packets, 0);                            // the times are of no use
        asf_.position(0);
        total_ = 0;
        uint32_t last = ~0u;
        for (bool first = true; asf_.next(o); first = false) {
            for (; last != o.packet; ) index_[++last] = uint32_t(total_);
            total_ += frames_in(o, first);
        }
        while (++last < asf_.packets) index_[last] = uint32_t(total_);
        return true;
    }

    void rewind() { start(0, 0); }
    void start(uint32_t packet, uint64_t number) {
        dec_->reset(number);
        asf_.position(packet);
        asf_.lost = 0;
        next_ = number; cur_ = kNone; left_ = missing_ = 0; object_ = {}; block_ = 0; first_ = packet == 0; ended_ = false;
    }

    // Makes `number` the frame in pcm_.
    bool load(uint64_t number, bool* corrupt) {
        if (number == cur_) return true;
        if (number < next_ || number - next_ > 32) jump(number);
        while (cur_ != number) {
            const uint64_t before = next_;
            const bool quiet = settle_ > next_;                    // the frames before the target lack what came before them
            if (!step(quiet ? nullptr : corrupt)) return false;
            if (next_ == before) return false;
        }
        return true;
    }

    // Decodes from a little before a frame: its overlap needs the frame before it, the first frame of an object needs the object before, and a frame can use the
    // envelope of an earlier one. So: from the object before the one that holds the frame before.
    void jump(uint64_t number) {
        const uint64_t want = number ? number - 1 : 0;
        uint32_t lo = 0, hi = asf_.packets;                        // number(lo) <= want
        uint64_t lo_n = 0, hi_n = total_, n;
        AsfReader::Object o;
        if (!dec_->can_start_anywhere() || want == 0) { rewind(); settle_ = 0; return; }
        for (uint32_t tries = 0; hi - lo > 1; ++tries) {           // the bit rate is constant: a guess in proportion is nearly right
            uint32_t p = lo + (hi - lo) / 2;
            if (tries < 6 && hi_n > lo_n) p = std::min(hi - 1, lo + 1 + uint32_t(double(want - std::min(lo_n, want)) * (hi - lo) / double(hi_n - lo_n)));
            if (find(p, o, n) && n <= want) { lo = p; lo_n = n; } else { hi = p; hi_n = std::max(n, lo_n); }
        }
        uint64_t from = 0;
        uint32_t p = lo;
        while (p) {
            --p;
            if (find(p, o, from) && (from < lo_n || p == 0)) break;
        }
        if (p == 0) from = 0;
        start(p, from);
        settle_ = number;
    }

    // The next frame into pcm_.
    bool step(bool* corrupt) {
        while (!missing_ && !left_) {
            const uint32_t bytes = asf_.format.block_bytes;
            if (object_.size >= bytes && block_ + bytes <= object_.size) {
                left_ = dec_->begin(object_.data + block_, first_);
                first_ = false;
                block_ += bytes;
                continue;
            }
            if (ended_) return false;
            if (!asf_.next(object_)) {
                ended_ = true;
                object_ = {};
                dec_->tail(pcm_.data());
                cur_ = next_++;
                return true;
            }
            block_ = 0;
            if (asf_.lost) {                                       // objects are missing: silence in their place, as far as the times tell how long
                if (corrupt) *corrupt = true;
                if (index_.empty()) {
                    const uint64_t n = number_by_time(object_.time);
                    if (n > next_ && n - next_ <= 32ull * asf_.lost + 32) missing_ = uint32_t(n - next_);
                }
                asf_.lost = 0;
            }
        }
        if (missing_) { --missing_; dec_->silence(pcm_.data()); }
        else { --left_; if (!dec_->frame(pcm_.data()) && corrupt) *corrupt = true; }
        cur_ = next_++;
        return true;
    }

    AsfReader asf_;
    std::unique_ptr<WmaDecoder> dec_;
    std::vector<float> pcm_;                                       // one frame, planar
    uint32_t n_ = 0, ch_ = 0;
    uint32_t time0_ = 0;
    uint64_t total_ = 0;                                           // frames in the file
    std::vector<uint32_t> index_;                                  // frame number at every packet; empty: from the times
    uint64_t cur_ = kNone, next_ = 0, settle_ = 0;                 // frame in pcm_, number of the next one, frames below this one are not to be heard
    AsfReader::Object object_ = {};
    uint32_t block_ = 0, left_ = 0, missing_ = 0;
    bool first_ = true, ended_ = false;
};

}  // namespace

std::unique_ptr<Backend> open_wma(ByteSource* src) {
    auto b = std::make_unique<WmaBackend>();
    if (!b->init(src)) return nullptr;
    return b;
}

}  // namespace nuea
