// Which of the modules that have a function at one address is in memory now: the one whose bytes are there. A function is compared when somebody asks for it, and not again
// until something wrote to its blocks. That needs no knowledge of the game's loader, and it also covers overlays that overlap in part, that stay after the game has
// unloaded them, or that are decompressed in place. ndskit's runtime/core.cpp (MIT, docs/THIRD_PARTY_ARM.md) does it that way; what is NUE's is the choice between two
// modules that both have the function (count).
#include "nue_legacy/arm/a32/module.hpp"

#include <algorithm>
#include <array>
#include <cstring>
#include <map>
#include <utility>

namespace nue::legacy::arm {
namespace {

// The checksum of zlib, eight bytes at a time: the first look at an overlay goes over all of it.
constexpr std::array<std::array<uint32_t, 256>, 8> make_tables() {
    std::array<std::array<uint32_t, 256>, 8> t{};
    for (uint32_t i = 0; i < 256; ++i) {
        uint32_t v = i;
        for (int k = 0; k < 8; ++k) v = v & 1 ? v >> 1 ^ 0xEDB88320u : v >> 1;
        t[0][i] = v;
    }
    for (uint32_t i = 0; i < 256; ++i) for (size_t n = 1; n < 8; ++n) t[n][i] = t[n - 1][i] >> 8 ^ t[0][t[n - 1][i] & 0xFF];
    return t;
}
constexpr std::array<std::array<uint32_t, 256>, 8> kTables = make_tables();

uint32_t crc32(uint32_t crc, const uint8_t* p, size_t n) {
    for (; n >= 8; p += 8, n -= 8) {
        uint32_t low, high;
        std::memcpy(&low, p, 4);
        std::memcpy(&high, p + 4, 4);
        low ^= crc;
        crc = kTables[7][low & 0xFF] ^ kTables[6][low >> 8 & 0xFF] ^ kTables[5][low >> 16 & 0xFF] ^ kTables[4][low >> 24] ^
              kTables[3][high & 0xFF] ^ kTables[2][high >> 8 & 0xFF] ^ kTables[1][high >> 16 & 0xFF] ^ kTables[0][high >> 24];
    }
    for (; n; ++p, --n) crc = crc >> 8 ^ kTables[0][(crc ^ *p) & 0xFF];
    return crc;
}

}  // namespace

void A32Code::prepare(Loaded& l) {
    l.span.clear();
    l.spans.clear();
    l.written.clear();
    l.changed = l.counted = 0;
    l.there = 0;
    l.answered = false;
    if (!read_ || !l.module || !l.module->extents || l.module->load_base || !l.module->entry_count) return;
    std::map<std::pair<uint32_t, uint32_t>, uint32_t> known;            // the landings of a function have its extent
    l.span.resize(l.module->entry_count);
    for (uint32_t row = 0; row < l.module->entry_count; ++row) {
        const A32Extent& e = l.module->extents[row];
        const auto [at, added] = known.emplace(std::pair(e.address, e.size), uint32_t(l.spans.size()));
        if (added) l.spans.push_back({e.address, e.size, e.crc, 0});
        l.span[row] = at->second;
    }
    l.written.assign(((l.high - l.low) >> kBlockShift) + 1, 0);
}

void A32Code::compare(Read read, const void* from) {
    read_ = read;
    from_ = from;
    for (Loaded& l : loaded_) prepare(l);
}

bool A32Code::there(Loaded& l, uint32_t span) const {
    Span& s = l.spans[span];
    if (const uint64_t when = s.checked >> 1) {
        bool same = l.changed <= when;
        if (!same && s.size) {
            const uint32_t last = (s.address - l.low + s.size - 1) >> kBlockShift;
            uint32_t block = (s.address - l.low) >> kBlockShift;
            while (block <= last && l.written[block] <= when) ++block;
            same = block > last;
        }
        if (same) return s.checked & 1;
    }
    uint8_t bytes[1024];
    uint32_t crc = ~0u;
    bool good = s.size != 0;
    for (uint32_t done = 0; good && done < s.size; done += sizeof bytes) {
        const uint32_t n = std::min<uint32_t>(sizeof bytes, s.size - done);
        good = read_(from_, s.address + done, bytes, n);
        if (good) crc = crc32(crc, bytes, n);
    }
    good = good && ~crc == s.crc;
    s.checked = change_ * 2 + uint32_t(good);
    return good;
}
uint32_t A32Code::count(Loaded& l) const {
    if (l.counted != l.changed + 1) {
        l.there = 0;
        for (uint32_t i = 0; i < l.spans.size(); ++i) l.there += there(l, i);
        l.counted = l.changed + 1;
    }
    return l.there;
}

A32Code::Link A32Code::choose(Link first) const {
    Link best{kNone, 0};
    for (Link link = first; link.module < kHost; link = loaded_[link.module].next[link.row]) {
        Loaded& l = loaded_[link.module];
        if (l.span.empty()) return best.module == kNone ? link : best;                  // it does not say what it was made from, and is taken at its word
        if (!there(l, l.span[link.row])) continue;
        if (best.module == kNone) { best = link; continue; }
        Loaded& b = loaded_[best.module];
        if (uint64_t(count(l)) * b.spans.size() > uint64_t(count(b)) * l.spans.size()) best = link;
    }
    return best;
}

bool A32Code::present(const Candidate& candidate) const {
    for (Loaded& l : loaded_) if (l.module && l.module == candidate.module) return l.span.empty() || there(l, l.span[candidate.index]);
    return false;
}

bool A32Code::forget(uint32_t address, uint32_t bytes) {
    if (!read_ || !bytes) return false;
    const uint64_t end = uint64_t(address) + bytes;
    ++change_;
    bool given = false;
    for (Loaded& l : loaded_) {
        if (l.span.empty() || address >= l.high || end <= l.low) continue;
        const uint32_t from = std::max(address, l.low) - l.low, to = uint32_t(std::min<uint64_t>(end, l.high)) - l.low - 1;
        std::fill(l.written.begin() + (from >> kBlockShift), l.written.begin() + (to >> kBlockShift) + 1, change_);
        l.changed = change_;
        given |= l.answered;
        l.answered = false;
    }
    return given;
}

}  // namespace nue::legacy::arm
