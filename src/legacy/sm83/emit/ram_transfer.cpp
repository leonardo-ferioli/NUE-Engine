// The routine that starts a transfer to object memory. While it runs the processor reaches nothing but high memory, so the program copies a few instructions there: start, count to 40, return. Where it puts them is
// anybody's guess, what they look like is not:
//
//   [DI | PUSH rr | LD r,n8]*   LDH (46),A  or  LDH (C),A   [LD r,n8]   DEC r   JR NZ,-3   [NOP | EI | POP rr]*   RET or RETI
//
// What the LD have as operands (the page that is copied, the count) is written by some programs after the copy, so it is read when the instruction runs. The shapes are those of the hardware's documentation (Pan Docs, OAM
// DMA Transfer) and of the common libraries. A place that only looks like the routine costs some bytes and does no harm: the translation of these bytes is right wherever they stand.
#include "emit/emit_text.hpp"
#include "emit/ram.hpp"

#include <algorithm>
#include <optional>
#include <utility>

namespace nue::legacy::sm83::recomp {
namespace {

constexpr size_t kMostBefore = 4, kMostBehind = 8;                 // instructions around the heart of it

bool loads(uint8_t op) { return (op & 0xC7) == 0x06 && op != 0x36; }                                     // LD r,n8
bool counts(uint8_t op) { return (op & 0xC7) == 0x05 && op != 0x35; }                                    // DEC r
bool prepares(uint8_t op) { return op == 0xF3 || (op & 0xCF) == 0xC5; }                                  // DI, PUSH
bool cleans_up(uint8_t op) { return op == 0x00 || op == 0xFB || (op & 0xCF) == 0xC1; }                   // NOP, EI, POP

struct Range { size_t from = 0, to = 0; };

// The routine around the instruction that starts the transfer, at `heart`, inside of the bank [low, high).
std::optional<Range> routine(const std::vector<uint8_t>& rom, size_t heart, size_t low, size_t high) {
    const auto byte = [&](size_t at) { return at < high ? int(rom[at]) : -1; };
    size_t at = heart;
    if (byte(at) == 0xE0 && byte(at + 1) == 0x46) at += 2;
    else if (byte(at) == 0xE2) at += 1;
    else return {};
    int counter = -1;
    if (byte(at) >= 0 && loads(uint8_t(byte(at)))) {
        counter = byte(at) >> 3 & 7;
        at += 2;
    }
    if (byte(at) < 0 || !counts(uint8_t(byte(at))) || (counter >= 0 && (byte(at) >> 3 & 7) != counter)) return {};
    if (byte(at + 1) != 0x20 || byte(at + 2) != 0xFD) return {};
    at += 3;
    for (size_t n = 0; n < kMostBehind && byte(at) >= 0 && cleans_up(uint8_t(byte(at))); ++n) ++at;
    if (byte(at) != 0xC9 && byte(at) != 0xD9) return {};

    Range r{heart, at + 1};
    for (size_t n = 0; n < kMostBefore; ++n) {
        if (r.from >= low + 2 && loads(rom[r.from - 2])) r.from -= 2;
        else if (r.from >= low + 1 && prepares(rom[r.from - 1])) r.from -= 1;
        else break;
    }
    return r;
}

// From an offset in the routine to its end.
RamPiece piece(const std::vector<uint8_t>& rom, size_t from, size_t to) {
    RamPiece p;
    p.bytes.assign(rom.begin() + std::ptrdiff_t(from), rom.begin() + std::ptrdiff_t(to));
    p.mask.assign(p.bytes.size(), 0xFF);
    for (size_t n = 0; n < p.bytes.size();) {
        uint8_t b[3] = {};
        for (size_t k = 0; k < 3 && n + k < p.bytes.size(); ++k) b[k] = p.bytes[n + k];
        isa::Instruction i = isa::decode(uint16_t(n), b);
        if (loads(b[0])) p.mask[n + 1] = i.operand = 0;
        p.code.emplace(uint16_t(n), i);
        n += i.length;
    }
    for (size_t k = 0; k < p.bytes.size(); ++k) p.bytes[k] &= p.mask[k];
    return p;
}

}  // namespace

std::vector<RamPiece> transfer_pieces(const std::vector<uint8_t>& rom) {
    using Key = std::pair<std::vector<uint8_t>, std::vector<uint8_t>>;                  // bytes and mask: many copies of one routine are one
    struct LongestFirst {
        bool operator()(const Key& a, const Key& b) const { return a.first.size() != b.first.size() ? a.first.size() > b.first.size() : a < b; }
    };
    std::map<Key, RamPiece, LongestFirst> found;
    for (size_t heart = 0; heart < rom.size(); ++heart) {
        if (rom[heart] != 0xE0 && rom[heart] != 0xE2) continue;
        const size_t low = heart & ~size_t(0x3FFF);
        const std::optional<Range> r = routine(rom, heart, low, std::min(rom.size(), low + 0x4000));
        if (!r) continue;
        for (size_t from = r->from; from < r->to;) {
            RamPiece p = piece(rom, from, r->to);
            const size_t length = p.code.at(0).length;
            RamPiece& known = found.try_emplace({p.bytes, p.mask}, p).first->second;
            if (from == r->from) {
                const Location where = at(uint16_t(from >> 14), uint16_t((from >> 14 ? 0x4000 : 0) | (from & 0x3FFF)));
                known.from += (known.from.empty() ? "" : ", ") + print("%02X:%04X", where.bank, where.address);
            }
            from += length;
        }
    }
    std::vector<RamPiece> out;
    for (auto& [key, p] : found) out.push_back(std::move(p));
    return out;
}

}  // namespace nue::legacy::sm83::recomp
