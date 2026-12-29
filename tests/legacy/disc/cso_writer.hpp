// Writes .cso files for the tests. The compressed blocks are Deflate streams with the fixed codes of its standard (RFC 1951, 3.2.6): literals, and runs of one byte as copies from a distance of 1.
#pragma once

#include "disc_images.hpp"

namespace disc_test {

class FixedDeflate {
public:
    static Bytes pack(const Bytes& data) {
        FixedDeflate d;
        d.bits(1, 1);                                              // the last block of the stream
        d.bits(1, 2);                                              // with the fixed codes
        for (size_t at = 0; at < data.size();) {
            size_t run = 1;
            while (at + run < data.size() && data[at + run] == data[at]) ++run;
            d.literal(data[at++]);
            for (--run; run >= 258; run -= 258, at += 258) {
                d.code(0xC5, 8);                                   // symbol 285: a length of 258
                d.code(0, 5);                                      // distance symbol 0: 1
            }
        }
        d.code(0, 7);                                              // symbol 256: the end
        return std::move(d.out_);
    }
private:
    void bit(uint32_t b) { if (used_ == 0) out_.push_back(0); out_.back() = uint8_t(out_.back() | b << used_); used_ = (used_ + 1) % 8; }
    void bits(uint32_t v, int n) { for (int i = 0; i < n; ++i) bit(v >> i & 1); }                    // numbers: the low bit first
    void code(uint32_t v, int n) { for (int i = n - 1; i >= 0; --i) bit(v >> i & 1); }               // codes: the high bit first
    void literal(uint32_t v) { if (v < 144) code(0x30 + v, 8); else code(0x190 + v - 144, 9); }
    Bytes out_;
    uint32_t used_ = 0;
};

enum class Blocks { stored, packed, shorter };                     // `shorter`: as real tools do, whichever has less
struct CsoOptions { Blocks blocks = Blocks::shorter; uint32_t block_bytes = 2048; uint8_t shift = 0, version = 1; };

inline Bytes make_cso(const Bytes& image, const CsoOptions& options = {}) {
    const size_t count = (image.size() + options.block_bytes - 1) / options.block_bytes;
    Bytes out = {'C', 'I', 'S', 'O'};
    add_little(out, 24, 4);
    add_little(out, image.size(), 8);
    add_little(out, options.block_bytes, 4);
    out.push_back(options.version);
    out.push_back(options.shift);
    add_little(out, 0, 2);
    out.resize(24 + (count + 1) * 4, 0);
    for (size_t i = 0; i <= count; ++i) {
        while (out.size() & ((size_t(1) << options.shift) - 1)) out.push_back(0);
        uint32_t word = uint32_t(out.size() >> options.shift);
        if (i < count) {
            const Bytes block = part(image, i * options.block_bytes, options.block_bytes), packed = FixedDeflate::pack(block);
            const bool stored = options.blocks == Blocks::stored || (options.blocks == Blocks::shorter && packed.size() >= block.size());
            if (stored) word |= 0x80000000u;
            add(out, stored ? block : packed);
        }
        for (size_t b = 0; b < 4; ++b) out[24 + i * 4 + b] = uint8_t(word >> 8 * b);
    }
    return out;
}

}  // namespace disc_test
