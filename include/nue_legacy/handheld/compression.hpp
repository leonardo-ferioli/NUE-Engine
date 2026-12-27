// The packed data that handhelds have in common: the formats that the BIOSes of Game Boy Advance and Nintendo DS unpack, and the one of the programs of Nintendo DS and
// Nintendo 3DS, which is unpacked from its end. Nothing here knows a console's memory, its registers or its time: the caller has them.
#pragma once
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace nue::legacy::handheld {

// The word in front of packed data. kind: 1 LZ, 2 Huffman, 3 run length, 8 differences. parameter: bits of a symbol (Huffman), bytes of a unit (differences).
struct Header { uint32_t kind = 0, parameter = 0, bytes = 0; };                             // bytes: when unpacked
constexpr Header header(uint32_t word) { return {word >> 4 & 15, word & 15, word >> 8}; }

// Both sides of an unpacking. The console's memories take bytes or halfwords, stop at their ends and give back what they give: that is up to whoever makes a Stream, and so
// is a title's callback behind read() (Nintendo DS).
class Stream {
public:
    virtual ~Stream() = default;
    virtual uint8_t read() = 0;                                                             // the next packed byte, after the header
    virtual uint32_t read_word() {                                                          // the next four, aligned: how Huffman's bits are read
        const uint32_t a = read(), b = read(), c = read(), d = read();
        return a | b << 8 | c << 16 | d << 24;
    }
    virtual void write(uint8_t value) = 0;                                                  // the next unpacked byte
    virtual uint8_t written(uint32_t distance) = 0;                                         // the byte that many before the next one: 1 is the last that was written
};

// Each writes `bytes` bytes, whatever the data say. False: they are damaged (a copy from before the start, a tree that leads out of itself, a width that does not exist).
bool unpack_lz(Stream& stream, uint32_t bytes);
bool unpack_huffman(Stream& stream, uint32_t bytes, uint32_t symbol_bits);                  // the tree comes first in the stream
bool unpack_run_length(Stream& stream, uint32_t bytes);
bool undo_differences(Stream& stream, uint32_t bytes, uint32_t unit);                       // running sums of units of 1 or 2 bytes

struct BitUnpack { uint32_t bytes = 0; uint32_t from_bits = 1, to_bits = 8; uint32_t offset = 0; };         // bytes: packed. offset: added to units; bit 31: also to those that are 0
bool unpack_bits(Stream& stream, const BitUnpack& info);                                    // writes whole words of 4 bytes

// The whole of a program, with its footer of 8 bytes and more at the end. What lies before the packed range stays as it is.
std::optional<std::vector<uint8_t>> unpack_backward(std::span<const uint8_t> bytes, std::string* error);

}  // namespace nue::legacy::handheld
