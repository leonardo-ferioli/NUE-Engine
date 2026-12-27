// Writes compressed disc images for the tests, after the description of the format in libchdr/chd.h: version 5 with and without compression, versions 3 and 4. Small encoders for Deflate (fixed codes, runs), FLAC
// (constant and verbatim) and MAME's Huffman codec; what needs a real compressor is in codec_data.inc. Nothing here comes from the module: checksums and error codes are computed by their definitions.
#pragma once

#include "nue_test.h"

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <utility>
#include <vector>

namespace chd_test {

using Bytes = std::vector<uint8_t>;

inline void put(Bytes& out, uint64_t value, unsigned bytes) { for (unsigned i = bytes; i-- > 0;) out.push_back(uint8_t(value >> i * 8)); }
inline void set(Bytes& out, size_t at, uint64_t value, unsigned bytes) { for (unsigned i = 0; i < bytes; ++i) out[at + i] = uint8_t(value >> (bytes - 1 - i) * 8); }
inline void add(Bytes& out, const Bytes& more) { out.insert(out.end(), more.begin(), more.end()); }
inline Bytes slice(const Bytes& b, size_t at, size_t length) { return Bytes(b.begin() + std::ptrdiff_t(at), b.begin() + std::ptrdiff_t(at + length)); }

// ---------------------------------------------------------------------------------------------------- checksums, bit by bit
inline uint32_t crc_high_first(const uint8_t* p, size_t n, unsigned width, uint32_t polynomial, uint32_t v) {
    const uint32_t top = 1u << (width - 1), mask = top | (top - 1);
    for (size_t i = 0; i < n; ++i) {
        v ^= uint32_t(p[i]) << (width - 8);
        for (int bit = 0; bit < 8; ++bit) v = (v << 1 ^ (v & top ? polynomial : 0)) & mask;
    }
    return v;
}
inline uint32_t crc_low_first(const uint8_t* p, size_t n, uint32_t polynomial, uint32_t v) {
    for (size_t i = 0; i < n; ++i) {
        v ^= p[i];
        for (int bit = 0; bit < 8; ++bit) v = v >> 1 ^ (v & 1 ? polynomial : 0);
    }
    return v;
}
inline uint16_t hunk_crc(const Bytes& b) { return uint16_t(crc_high_first(b.data(), b.size(), 16, 0x1021, 0xFFFF)); }
inline uint32_t crc32(const Bytes& b) { return ~crc_low_first(b.data(), b.size(), 0xEDB88320, 0xFFFFFFFF); }

// ---------------------------------------------------------------------------------------------------- a sector's error correction, by its definition (ECMA-130, annex A)
// Multiplication in the field of 256 elements with x^8 + x^4 + x^3 + x^2 + 1.
inline uint8_t times(uint8_t a, uint8_t b) {
    uint32_t product = 0;
    for (int i = 0; i < 8; ++i) if (b >> i & 1) product ^= uint32_t(a) << i;
    for (int i = 14; i >= 8; --i) if (product >> i & 1) product ^= 0x11Du << (i - 8);
    return uint8_t(product);
}
// Every line of the two codes, with its two parity bytes at the end, gives 0 when it is added up, and also when each byte is first multiplied by the power of x that counts the bytes after it.
template <class Line> bool lines_are_right(const uint8_t* sector, uint32_t lines, uint32_t length, const Line& position) {
    const bool mode2 = sector[15] == 2;                            // the code of mode 2 sees zeros in place of the header
    for (uint32_t line = 0; line < lines; ++line) {
        uint8_t sum = 0, weighted = 0;
        for (uint32_t i = 0; i < length; ++i) {
            const uint32_t at = position(line, i);
            const uint8_t byte = mode2 && at < 4 ? 0 : sector[12 + at];
            sum ^= byte;
            weighted = uint8_t(times(weighted, 2) ^ byte);
        }
        if (sum || weighted) return false;
    }
    return true;
}
inline uint32_t p_position(uint32_t line, uint32_t i) { return line + 86 * i; }                                                     // 86 lines of 24 and 2 bytes
inline uint32_t q_position(uint32_t line, uint32_t i) { return i < 43 ? (86 * (line / 2) + line % 2 + 88 * i) % 2236 : 2236 + line + 52 * (i - 43); }        // 52 lines of 43 and 2
inline bool correction_is_right(const uint8_t* sector) { return lines_are_right(sector, 86, 26, p_position) && lines_are_right(sector, 52, 45, q_position); }
// The two parity bytes a, b of a line: a + b = sum, a * x + b = weighted sum. So a * (x + 1) = both.
template <class Line> void write_parity(uint8_t* sector, uint32_t lines, uint32_t length, const Line& position) {
    const bool mode2 = sector[15] == 2;
    for (uint32_t line = 0; line < lines; ++line) {
        uint8_t sum = 0, weighted = 0;
        for (uint32_t i = 0; i < length; ++i) {
            const uint32_t at = position(line, i);
            const uint8_t byte = mode2 && at < 4 ? 0 : sector[12 + at];
            sum ^= byte;
            weighted = uint8_t(times(weighted, 2) ^ byte);
        }
        weighted = times(times(weighted, 2), 2);
        uint8_t a = 0;
        while (uint8_t(times(a, 3)) != uint8_t(sum ^ weighted)) ++a;
        sector[12 + position(line, length)] = a;
        sector[12 + position(line, length + 1)] = uint8_t(a ^ sum);
    }
}
inline void write_correction(uint8_t* sector) {
    write_parity(sector, 86, 24, p_position);
    write_parity(sector, 52, 43, q_position);
}
inline uint32_t sector_check(const uint8_t* from, size_t bytes) { return crc_low_first(from, bytes, 0xD8018001, 0); }
inline uint32_t little(const uint8_t* p) { return uint32_t(p[3]) << 24 | uint32_t(p[2]) << 16 | uint32_t(p[1]) << 8 | p[0]; }

// A whole sector of mode 1 at minute, second, frame (as they are written: BCD), data bytes all `fill`.
inline Bytes mode1_sector(uint8_t minute, uint8_t second, uint8_t frame, uint8_t fill) {
    Bytes s(2352, 0);
    std::memset(&s[1], 0xFF, 10);
    s[12] = minute; s[13] = second; s[14] = frame; s[15] = 1;
    std::memset(&s[16], fill, 2048);
    const uint32_t check = sector_check(s.data(), 2064);
    for (int i = 0; i < 4; ++i) s[size_t(2064 + i)] = uint8_t(check >> i * 8);
    write_correction(s.data());
    return s;
}

// ---------------------------------------------------------------------------------------------------- Deflate: one block with the fixed codes, runs of a byte as copies from one byte before
class LowFirst {                                                   // bits from the lowest of a byte on
public:
    Bytes bytes;
    void bits(uint32_t value, unsigned count) { for (unsigned i = 0; i < count; ++i) bit(value >> i & 1); }
    void code(uint32_t value, unsigned count) { for (unsigned i = count; i-- > 0;) bit(value >> i & 1); }               // a Huffman code: its highest bit first
private:
    void bit(uint32_t b) { if (used_ == 0) bytes.push_back(0); bytes.back() = uint8_t(bytes.back() | b << used_); used_ = (used_ + 1) % 8; }
    unsigned used_ = 0;
};
inline Bytes deflate_runs(const Bytes& data) {
    LowFirst out;
    out.bits(1, 1);
    out.bits(1, 2);
    const auto literal = [&](uint8_t v) { if (v < 144) out.code(0x30u + v, 8); else out.code(0x190u + (v - 144), 9); };
    for (size_t i = 0; i < data.size();) {
        size_t run = 1;
        while (i + run < data.size() && data[i + run] == data[i]) ++run;
        literal(data[i]);
        size_t left = run - 1;
        while (left >= 3) {
            const size_t copied = left >= 258 ? 258 : left < 10 ? left : 10;
            if (copied == 258) out.code(0xC5, 8); else out.code(uint32_t(copied - 2), 7);                                  // 285, or 257 and what is more than 3
            out.code(0, 5);
            left -= copied;
        }
        for (; left > 0; --left) literal(data[i]);
        i += run;
    }
    out.code(0, 7);
    return out.bytes;
}

// ---------------------------------------------------------------------------------------------------- bits from the highest of a byte on
class HighFirst {
public:
    Bytes bytes;
    void bits(uint32_t value, unsigned count) { for (unsigned i = count; i-- > 0;) { if (used_ == 0) bytes.push_back(0); bytes.back() = uint8_t(bytes.back() | (value >> i & 1) << (7 - used_)); used_ = (used_ + 1) % 8; } }
    void align() { used_ = 0; }
private:
    unsigned used_ = 0;
};

// FLAC frames of stereo samples without the file's header, as the image keeps them: a channel that does not change is one sample, any other is written out.
inline Bytes flac_frames(const std::vector<int16_t>& samples, uint32_t block) {
    Bytes out;
    const uint32_t count = uint32_t(samples.size() / 2);
    for (uint32_t at = 0, number = 0; at < count; at += block, ++number) {
        const uint32_t length = count - at < block ? count - at : block;
        HighFirst f;
        f.bits(0xFFF8, 16);                                        // synchronization, blocks of one length
        f.bits(7, 4);                                              // the length follows in 16 bits
        f.bits(9, 4);                                              // 44.1 kHz
        f.bits(1, 4);                                              // two channels, each by itself
        f.bits(4, 3);                                              // 16 bits
        f.bits(0, 1);
        f.bits(number, 8);                                         // below 128, one byte
        f.bits(length - 1, 16);
        f.bits(crc_high_first(f.bytes.data(), f.bytes.size(), 8, 0x07, 0), 8);
        for (uint32_t channel = 0; channel < 2; ++channel) {
            bool constant = true;
            for (uint32_t i = 1; i < length; ++i) constant = constant && samples[(at + i) * 2 + channel] == samples[at * 2 + channel];
            f.bits(constant ? 0 : 2, 8);
            for (uint32_t i = 0; i < (constant ? 1 : length); ++i) f.bits(uint16_t(samples[(at + i) * 2 + channel]), 16);
        }
        f.align();
        f.bits(crc_high_first(f.bytes.data(), f.bytes.size(), 16, 0x8005, 0), 16);
        add(out, f.bytes);
    }
    return out;
}

// MAME's Huffman codec with one tree: 1 bit for 0, 8 for 1, 9 for each other byte. The lengths come first, themselves in a code of 2 bits for "again", 1, 8 and 9.
inline Bytes huffman(const Bytes& data) {
    HighFirst out;
    out.bits(2, 3);                                                // of the small code: length of 0, "again"
    out.bits(1, 3);                                                // the lengths follow from 2 on
    for (int symbol = 2; symbol <= 10; ++symbol) out.bits(symbol == 2 || symbol == 9 || symbol == 10 ? 2 : 0, 3);
    out.bits(7, 3);                                                // no more
    out.bits(1, 2);                                                // byte 0: 1 bit
    out.bits(2, 2);                                                // byte 1: 8
    out.bits(3, 2);                                                // byte 2: 9
    out.bits(0, 2); out.bits(7, 3); out.bits(253 - 9, 8);          // and the 253 that follow
    for (const uint8_t b : data) {
        if (b == 0) out.bits(1, 1);
        else if (b == 1) out.bits(127, 8);
        else out.bits(uint32_t(b - 2), 9);
    }
    return out.bytes;
}

// ---------------------------------------------------------------------------------------------------- the image
struct Record { std::string tag; Bytes bytes; };
inline Record line(const std::string& tag, const std::string& text) { Bytes b(text.begin(), text.end()); b.push_back(0); return {tag, b}; }

struct Hunk {
    enum Kind : uint8_t { codec0, codec1, codec2, codec3, plain, same } kind = plain;
    Bytes stored;                                                  // of `plain`, the hunk
    uint16_t crc = 0;                                              // of the hunk as it is read
    uint32_t earlier = 0;                                          // of `same`
};
inline Hunk packed(uint8_t codec, Bytes stored, const Bytes& hunk) { return {Hunk::Kind(codec), std::move(stored), hunk_crc(hunk), 0}; }
inline Hunk unpacked(const Bytes& hunk) { return {Hunk::plain, hunk, hunk_crc(hunk), 0}; }
inline Hunk same_as(uint32_t earlier) { return {Hunk::same, {}, 0, earlier}; }

// The records, each with the place of the next, for a file in which they begin at `at`.
inline Bytes chain(const std::vector<Record>& records, uint64_t at) {
    Bytes out;
    for (size_t i = 0; i < records.size(); ++i) {
        const uint64_t next = at + out.size() + 16 + records[i].bytes.size();
        for (const char c : records[i].tag) out.push_back(uint8_t(c));
        put(out, records[i].bytes.size() | 1u << 24, 4);
        put(out, i + 1 < records.size() ? next : 0, 8);
        add(out, records[i].bytes);
    }
    return out;
}

inline Bytes header_v5(const std::vector<std::string>& codecs, uint64_t length, uint64_t map, uint64_t records, uint32_t hunk_bytes, uint32_t unit_bytes) {
    Bytes h;
    for (const char c : std::string("MComprHD")) h.push_back(uint8_t(c));
    put(h, 124, 4);
    put(h, 5, 4);
    for (size_t i = 0; i < 4; ++i) for (size_t c = 0; c < 4; ++c) h.push_back(i < codecs.size() ? uint8_t(codecs[i][c]) : 0);
    put(h, length, 8);
    put(h, map, 8);
    put(h, records, 8);
    put(h, hunk_bytes, 4);
    put(h, unit_bytes, 4);
    h.resize(124, 0);                                              // the hashes, which nobody compares, and no parent
    return h;
}

// Version 5 without compression: a table of 4 bytes for each hunk, and the hunks at multiples of their length. A hunk of zeros is not in the file; its place is 0.
inline Bytes plain_image(Bytes data, uint32_t hunk_bytes, uint32_t unit_bytes, const std::vector<Record>& records) {
    const uint64_t length = data.size();
    data.resize((data.size() + hunk_bytes - 1) / hunk_bytes * hunk_bytes, 0);
    const uint32_t count = uint32_t(data.size() / hunk_bytes);
    const uint64_t map = 124, texts = map + uint64_t(count) * 4;
    Bytes file = header_v5({}, length, map, records.empty() ? 0 : texts, hunk_bytes, unit_bytes);
    file.resize(size_t(texts), 0);
    add(file, chain(records, texts));
    file.push_back(0);                                             // the table must not end the file
    for (uint32_t n = 0; n < count; ++n) {
        const Bytes hunk = slice(data, size_t(n) * hunk_bytes, hunk_bytes);
        if (hunk == Bytes(hunk_bytes, 0)) continue;
        file.resize((file.size() + hunk_bytes - 1) / hunk_bytes * hunk_bytes, 0);
        set(file, size_t(map + n * 4), file.size() / hunk_bytes, 4);
        add(file, hunk);
    }
    return file;
}

// Version 5 with compression: hunks one after the other, then the table: the kinds in a Huffman code (here 4 bits for each of the 16), then the lengths and checksums.
inline Bytes packed_image(const std::vector<std::string>& codecs, const std::vector<Hunk>& hunks, uint64_t length, uint32_t hunk_bytes, uint32_t unit_bytes, const std::vector<Record>& records) {
    const Bytes texts = chain(records, 124);
    const uint64_t first = 124 + texts.size();
    Bytes data, whole;
    HighFirst map;
    for (int i = 0; i < 16; ++i) map.bits(4, 4);
    for (const Hunk& h : hunks) map.bits(h.kind, 4);
    for (const Hunk& h : hunks) {
        put(whole, h.kind, 1);
        put(whole, h.stored.size(), 3);
        put(whole, h.kind == Hunk::same ? h.earlier : first + data.size(), 6);
        put(whole, h.crc, 2);
        if (h.kind == Hunk::same) { map.bits(h.earlier, 16); continue; }
        if (h.kind != Hunk::plain) map.bits(uint32_t(h.stored.size()), 24);
        map.bits(h.crc, 16);
        add(data, h.stored);
    }
    Bytes file = header_v5(codecs, length, first + data.size(), records.empty() ? 0 : 124, hunk_bytes, unit_bytes);
    add(file, texts);
    add(file, data);
    put(file, map.bytes.size(), 4);
    put(file, first, 6);
    put(file, hunk_crc(whole), 2);
    put(file, 24, 1);
    put(file, 16, 1);
    put(file, 16, 1);
    put(file, 0, 1);
    add(file, map.bytes);
    return file;
}

// Versions 3 and 4: `compression` 0 none, 1 or 2 Deflate. The table follows the header: place, checksum, length, kind (1 compressed, 2 not, 3 eight bytes again and again, 4 as an earlier one).
struct OldHunk { uint8_t kind = 2; Bytes stored; Bytes whole; uint64_t place = 0; };
inline Bytes old_image(unsigned version, uint32_t compression, const std::vector<OldHunk>& hunks, uint32_t hunk_bytes, const std::vector<Record>& records) {
    const uint32_t header = version == 3 ? 120 : 108;
    const uint64_t map = header, texts = map + (hunks.size() + 1) * 16;
    const Bytes text = chain(records, texts);
    Bytes file;
    for (const char c : std::string("MComprHD")) file.push_back(uint8_t(c));
    put(file, header, 4);
    put(file, version, 4);
    put(file, 0, 4);
    put(file, compression, 4);
    put(file, hunks.size(), 4);
    put(file, uint64_t(hunks.size()) * hunk_bytes, 8);
    put(file, records.empty() ? 0 : texts, 8);
    if (version == 3) file.resize(76, 0);
    put(file, hunk_bytes, 4);
    file.resize(header, 0);
    Bytes data;
    for (const OldHunk& h : hunks) {
        put(file, h.kind <= 2 ? texts + text.size() + data.size() : h.place, 8);
        put(file, crc32(h.whole), 4);
        put(file, h.stored.size() & 0xFFFF, 2);
        put(file, h.stored.size() >> 16, 1);
        put(file, h.kind, 1);
        if (h.kind <= 2) add(data, h.stored);
    }
    for (const char c : std::string("EndOfListCookie")) file.push_back(uint8_t(c));
    file.push_back(0);
    add(file, text);
    add(file, data);
    return file;
}

// ---------------------------------------------------------------------------------------------------- contents and files
inline constexpr uint32_t kFrame = 2448, kHunk = 8 * kFrame;

// What codec_data.py compressed.
inline uint8_t test_pattern(uint32_t frame, uint32_t i) { return uint8_t(i / 64 * 3 + i % 64 * ((frame & 1) + 1)); }
// Frames of 2352 bytes with zeros for subcode.
inline Bytes with_subcode(const Bytes& sectors) {
    Bytes out;
    for (size_t at = 0; at < sectors.size(); at += 2352) { add(out, slice(sectors, at, 2352)); out.resize(out.size() + 96, 0); }
    return out;
}
// What the codecs for CDs store: a bit for each sector whose synchronization and correction the reader makes again, the length of the first stream, the sectors, the subcode.
inline Bytes cd_codec(uint8_t made_again, const Bytes& sectors, const Bytes& subcode) {
    Bytes out{made_again};
    put(out, sectors.size(), 2);
    add(out, sectors);
    add(out, subcode);
    return out;
}

// A folder for one test, gone when it ends.
class Folder {
public:
    Folder() : path_(std::filesystem::temp_directory_path() / ("nue_chd_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()))) { std::filesystem::create_directories(path_); }
    ~Folder() { std::error_code e; std::filesystem::remove_all(path_, e); }
    Folder(const Folder&) = delete;
    Folder& operator=(const Folder&) = delete;
    std::string name(const std::string& file) const { return (path_ / file).string(); }
    std::string write(const std::string& file, const Bytes& bytes) const {
        const std::string path = name(file);
        std::FILE* f = std::fopen(path.c_str(), "wb");
        CHECK(f != nullptr);
        if (f) { CHECK_EQ(std::fwrite(bytes.data(), 1, bytes.size(), f), bytes.size()); std::fclose(f); }
        return path;
    }
private:
    std::filesystem::path path_;
};

inline bool contains(const std::string& text, const char* piece) { return text.find(piece) != std::string::npos; }

}  // namespace chd_test
