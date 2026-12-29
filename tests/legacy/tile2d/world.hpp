// What the tests of the 2D engine draw from: memory in pages, tiles written as text, palettes whose colours are their numbers, object memory, and lines as text again.
#pragma once
#include "nue_legacy/tile2d/line.hpp"
#include "nue_test.h"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace world {
using namespace nue::legacy::tile2d;

class Memory {
public:
    explicit Memory(uint32_t pages) : bytes(size_t(pages) << kPageShift), pages_(pages) {
        for (uint32_t i = 0; i < pages; ++i) pages_[i] = bytes.data() + (size_t(i) << kPageShift);
    }
    Memory(const Memory&) = delete;
    Memory& operator=(const Memory&) = delete;

    View view() const { return View{pages_}; }
    void take_page(uint32_t page) { pages_[page] = nullptr; }
    void half(uint32_t at, uint32_t v) {
        bytes[at] = uint8_t(v);
        bytes[at + 1] = uint8_t(v >> 8);
    }
    // 64 pixels from the upper left on, a hexadecimal digit each; '.' is 0, spaces count for nothing.
    void tile(uint32_t at, bool colors256, const char* pixels) {
        for (uint32_t i = 0; *pixels; ++pixels) {
            if (*pixels == ' ') continue;
            const uint32_t v = *pixels == '.' ? 0u : *pixels <= '9' ? uint32_t(*pixels - '0') : uint32_t(*pixels - 'A' + 10);
            if (colors256) bytes[at + i] = uint8_t(v);
            else if (i & 1) bytes[at + i / 2] = uint8_t((bytes[at + i / 2] & 15) | v << 4);
            else bytes[at + i / 2] = uint8_t(v);
            ++i;
        }
    }
    void fill(uint32_t at, uint32_t count, uint8_t v) {
        for (uint32_t i = 0; i < count; ++i) bytes[at + i] = v;
    }

    std::vector<uint8_t> bytes;

private:
    std::vector<const uint8_t*> pages_;
};

// Colour n of the standard palette is n; colour n of extended palette p is 0x1000 + 256 p + n.
struct Colors {
    Colors() {
        for (uint32_t i = 0; i < 256; ++i) standard[i] = uint16_t(i);
        for (uint32_t i = 0; i < 4096; ++i) extended[i] = uint16_t(0x1000 + i);
    }
    Palette plain() const { return {standard.data(), nullptr}; }
    Palette both() const { return {standard.data(), extended.data()}; }
    std::array<uint16_t, 256> standard;
    std::array<uint16_t, 4096> extended;
};

// Object memory; every object is hidden until it is placed.
struct Objects {
    Objects() {
        for (uint32_t n = 0; n < 128; ++n) half(n * 8, 0x200);
    }
    void half(uint32_t at, uint32_t v) {
        bytes[at] = uint8_t(v);
        bytes[at + 1] = uint8_t(v >> 8);
    }
    // `first`, `second`, `third`: what the three words have besides these.
    void place(uint32_t n, int32_t x, int32_t y, uint32_t shape, uint32_t size, uint32_t tile, uint32_t first = 0, uint32_t second = 0, uint32_t third = 0) {
        half(n * 8, (uint32_t(y) & 0xFF) | shape << 14 | first);
        half(n * 8 + 2, (uint32_t(x) & 0x1FF) | size << 14 | second);
        half(n * 8 + 4, tile | third);
    }
    void matrix(uint32_t n, int32_t dx, int32_t dmx, int32_t dy, int32_t dmy) {
        half(n * 32 + 6, uint32_t(dx));
        half(n * 32 + 14, uint32_t(dmx));
        half(n * 32 + 22, uint32_t(dy));
        half(n * 32 + 30, uint32_t(dmy));
    }
    std::array<uint8_t, 1024> bytes{};
};
inline constexpr uint32_t kSquare = 0, kWide = 1, kTall = 2;                        // shapes
// First word.
inline constexpr uint32_t kTurned = 0x100, kDouble = 0x200, kBlended = 0x400, kCutsWindow = 0x800, kBitmap = 0xC00, kMosaic = 0x1000, kColors256 = 0x2000;
inline constexpr uint32_t kMirrorAcross = 0x1000, kMirrorDown = 0x2000;             // second word
constexpr uint32_t priority(uint32_t n) { return n << 10; }                         // third word
constexpr uint32_t palette(uint32_t n) { return n << 12; }
constexpr uint32_t matrix(uint32_t n) { return n << 9; }                            // second word

// A line as text: '.' is a hole, otherwise the last hexadecimal digit of the colour.
inline char letter(uint16_t color) { return color & kOpaque ? "0123456789ABCDEF"[color & 15] : '.'; }
inline std::string text(const Line& line, uint32_t from, uint32_t count) {
    std::string s;
    for (uint32_t x = from; x < from + count; ++x) s += letter(line[x]);
    return s;
}
inline std::string text(const ObjectLine& line, uint32_t from, uint32_t count) {
    std::string s;
    for (uint32_t x = from; x < from + count; ++x) s += letter(line[x].color);
    return s;
}
#define CHECK_LINE(line, from, expected) \
    do { const std::string expected_ = expected; const std::string is_ = world::text(line, from, uint32_t(expected_.size())); CHECK_STR(is_.c_str(), expected_.c_str()); } while (0)

// The same numbers on every machine.
class Random {
public:
    explicit Random(uint32_t seed) : state_(seed * 2654435761u + 1) {}
    uint32_t next() {
        state_ ^= state_ << 13;
        state_ ^= state_ >> 17;
        state_ ^= state_ << 5;
        return state_;
    }
    uint32_t below(uint32_t n) { return (next() >> 8) % n; }
    int32_t between(int32_t least, int32_t most) { return least + int32_t(below(uint32_t(most - least + 1))); }
    bool one_in(uint32_t n) { return below(n) == 0; }
    // Bytes of which many are 0 in one half or both, and many repeat.
    void fill(std::vector<uint8_t>& bytes) {
        for (uint8_t& b : bytes) {
            const uint32_t v = next() >> 8;
            b = uint8_t((v & 0x100 ? v & 0x0F : 0) | (v & 0x200 ? v & 0xF0 : 0));
        }
    }

private:
    uint32_t state_;
};

}  // namespace world
