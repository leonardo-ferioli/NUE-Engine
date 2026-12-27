// LZ from the end: a program of the Nintendo DS or the Nintendo 3DS grows upwards over its own packed bytes, so it is read and written from the last byte to the first.
//
//   bytes that stay | packed bytes, FF up to a multiple of 4, 24 bits length of the packed range with this footer | 8 bits length of the footer, 32 bits growth
#include "nue_legacy/handheld/compression.hpp"

namespace nue::legacy::handheld {
namespace {
uint32_t word(const uint8_t* p) { return p[0] | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24; }
constexpr size_t kMost = size_t(256) << 20;     // more than any of these consoles has: a damaged footer does not ask for gigabytes
}  // namespace

std::optional<std::vector<uint8_t>> unpack_backward(std::span<const uint8_t> bytes, std::string* error) {
    const auto damaged = [&](const char* what) -> std::optional<std::vector<uint8_t>> {
        if (error) *error = std::string("the packed program is damaged: ") + what;
        return std::nullopt;
    };
    if (bytes.size() < 8) return damaged("it is shorter than its footer");
    const uint32_t lengths = word(bytes.data() + bytes.size() - 8), growth = word(bytes.data() + bytes.size() - 4);
    const size_t range = lengths & 0xFFFFFF, footer = lengths >> 24;
    if (footer < 8 || footer > range || range > bytes.size()) return damaged("the lengths in its footer do not fit");
    if (bytes.size() + size_t(growth) > kMost) return damaged("its footer asks for more memory than the console has");

    std::vector<uint8_t> out(bytes.begin(), bytes.end());
    out.resize(bytes.size() + growth);
    const size_t stop = bytes.size() - range;
    size_t from = bytes.size() - footer, to = out.size();
    while (from > stop) {
        uint32_t flags = bytes[--from];
        for (uint32_t item = 0; item < 8 && from > stop; ++item, flags <<= 1) {
            if (!(flags & 0x80)) {
                if (to == stop) return damaged("it unpacks to more than its footer says");
                out[--to] = bytes[--from];
                continue;
            }
            if (from - stop < 2) return damaged("it ends in the middle of a copy");
            const uint32_t high = bytes[--from], low = bytes[--from];
            const size_t distance = ((high & 15) << 8 | low) + 3;
            for (uint32_t length = (high >> 4) + 3; length; --length) {
                if (to == stop) return damaged("it unpacks to more than its footer says");
                if (to - 1 + distance >= out.size()) return damaged("it copies from behind its end");
                --to;
                out[to] = out[to + distance];
            }
        }
    }
    return out;
}

}  // namespace nue::legacy::handheld
