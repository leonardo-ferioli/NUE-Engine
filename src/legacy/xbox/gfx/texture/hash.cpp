#include "texture/hash.hpp"

#include <algorithm>
#include <bit>
#include <cstring>

namespace nue::legacy::xbox::gfx::tex {
namespace {

// Four sums side by side, which a processor computes at the same time. Every step can be undone when the word is known, so a sum never forgets a difference.
struct Sums {
    static constexpr uint64_t kFactor = 0x9E3779B97F4A7C15;         // odd
    uint64_t sum[4] = {0x243F6A8885A308D3, 0x13198A2E03707344, 0xA4093822299F31D0, 0x082EFA98EC4E6C89};

    void line(const uint8_t* bytes) {
        uint64_t w[8];
        std::memcpy(w, bytes, sizeof w);
        for (unsigned n = 0; n < 8; ++n) { uint64_t& s = sum[n & 3]; s = std::rotl((s ^ w[n]) * kFactor, 29); }
    }
    void rest(const uint8_t* bytes, size_t count) {                 // fewer than 64, filled with zeros
        uint8_t full[64] = {};
        std::memcpy(full, bytes, count);
        line(full);
    }
    uint64_t end(uint64_t count) const {
        uint64_t h = count;
        for (const uint64_t s : sum) { h = (h ^ s) * kFactor; h ^= h >> 32; }
        return h;
    }
};

}  // namespace

uint64_t hash_bytes(const uint8_t* bytes, size_t count) {
    Sums s;
    size_t at = 0;
    for (; at + 64 <= count; at += 64) s.line(bytes + at);
    if (at < count) s.rest(bytes + at, count - at);
    return s.end(count);
}

uint64_t hash_part(const uint8_t* page, uint32_t part, uint32_t first, uint32_t end) {
    Sums s;
    for (uint32_t line = part * 64; line < 4096; line += 1024) {
        const uint32_t a = std::max(line, first), b = std::min(line + 64, end);
        if (a >= b) continue;
        if (b - a == 64) s.line(page + a);
        else s.rest(page + a, b - a);
    }
    return s.end(end - first);
}

}  // namespace nue::legacy::xbox::gfx::tex
