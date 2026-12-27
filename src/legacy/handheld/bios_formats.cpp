// The formats that the BIOSes of Game Boy Advance and Nintendo DS unpack. Written from their descriptions (docs/THIRD_PARTY_ARM.md).
#include "nue_legacy/handheld/compression.hpp"

namespace nue::legacy::handheld {

// Groups of a byte of flags, the highest first, and eight items: a byte, or two bytes that say how much to copy (3 to 18) from how far back (1 to 4096).
bool unpack_lz(Stream& s, uint32_t bytes) {
    bool good = true;
    for (uint32_t done = 0; done < bytes;) {
        uint32_t flags = s.read();
        for (uint32_t item = 0; item < 8 && done < bytes; ++item, flags <<= 1) {
            if (!(flags & 0x80)) {
                s.write(s.read());
                ++done;
                continue;
            }
            const uint32_t first = s.read(), second = s.read();
            const uint32_t distance = ((first & 15) << 8 | second) + 1;
            if (distance > done) good = false;                                      // the console copies what happens to be there, and so does the caller's memory
            for (uint32_t length = (first >> 4) + 3; length && done < bytes; --length, ++done) s.write(s.written(distance));
        }
    }
    return good;
}

// A tree of bytes whose first says how long it is, then bits in words of 32, the highest first. A node has the way to its two children, which lie side by side, in bits 0 to
// 5; bit 7 and bit 6 say that the left and the right one are symbols. The first symbol is the lowest in the unpacked byte.
bool unpack_huffman(Stream& s, uint32_t bytes, uint32_t symbol_bits) {
    if (symbol_bits != 4 && symbol_bits != 8) return false;
    uint8_t tree[512];
    tree[0] = s.read();
    const uint32_t size = (tree[0] + 1u) * 2;
    for (uint32_t i = 1; i < size; ++i) tree[i] = s.read();
    const uint32_t mask = (1u << symbol_bits) - 1;
    uint32_t node = 1, word = 0, bits = 0, gathered = 0, gathered_bits = 0;
    for (uint32_t done = 0; done < bytes;) {
        if (bits == 0) {
            word = s.read_word();
            bits = 32;
        }
        const uint32_t side = word >> 31;
        word <<= 1;
        --bits;
        const uint32_t child = (node & ~1u) + (tree[node] & 63u) * 2 + 2 + side;    // always behind its parent: no way leads round
        if (child >= size) return false;
        if (!(tree[node] & (side ? 0x40 : 0x80))) {
            node = child;
            continue;
        }
        node = 1;
        gathered |= (tree[child] & mask) << gathered_bits;
        gathered_bits += symbol_bits;
        if (gathered_bits == 8) {
            s.write(uint8_t(gathered));
            gathered = gathered_bits = 0;
            ++done;
        }
    }
    return true;
}

// A byte says: bit 7 and a length, 3 to 130 times the next byte; or a length, 1 to 128 bytes as they are.
bool unpack_run_length(Stream& s, uint32_t bytes) {
    for (uint32_t done = 0; done < bytes;) {
        const uint32_t flag = s.read();
        const bool run = (flag & 0x80) != 0;
        const uint8_t value = run ? s.read() : uint8_t(0);
        for (uint32_t length = (flag & 0x7F) + (run ? 3 : 1); length && done < bytes; --length, ++done) s.write(run ? value : s.read());
    }
    return true;
}

bool undo_differences(Stream& s, uint32_t bytes, uint32_t unit) {
    if (unit != 1 && unit != 2) return false;
    uint32_t sum = 0;
    for (uint32_t done = 0; done + unit <= bytes; done += unit) {
        uint32_t difference = s.read();
        if (unit == 2) difference |= uint32_t(s.read()) << 8;
        sum += difference;
        s.write(uint8_t(sum));
        if (unit == 2) s.write(uint8_t(sum >> 8));
    }
    return true;
}

bool unpack_bits(Stream& s, const BitUnpack& info) {
    const auto power = [](uint32_t v, uint32_t most) { return v != 0 && v <= most && (v & (v - 1)) == 0; };
    if (!power(info.from_bits, 8) || !power(info.to_bits, 32)) return false;
    const uint32_t mask = (1u << info.from_bits) - 1, offset = info.offset & 0x7FFFFFFF;
    const bool zero_too = info.offset >> 31 != 0;
    uint32_t out = 0, filled = 0;
    for (uint32_t i = 0; i < info.bytes; ++i) {
        uint32_t packed = s.read();
        for (uint32_t bit = 0; bit < 8; bit += info.from_bits, packed >>= info.from_bits) {
            uint32_t unit = packed & mask;
            if (unit || zero_too) unit += offset;
            out |= unit << filled;                                                  // a sum that is too wide runs into its neighbour
            filled += info.to_bits;
            if (filled < 32) continue;
            for (uint32_t b = 0; b < 32; b += 8) s.write(uint8_t(out >> b));
            out = filled = 0;
        }
    }
    return true;
}

}  // namespace nue::legacy::handheld
