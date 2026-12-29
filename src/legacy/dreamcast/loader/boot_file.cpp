// The order in which the boot file of a CD lies on the disc, and how the console's ROM undoes it. The numbers of the generator and the sizes of the parts are facts of that ROM; the code is NUE's own.
#include "nue_legacy/dreamcast/loader/program.hpp"

#include "nue/core.h"

#include <algorithm>
#include <cstring>
#include <utility>

namespace nue::legacy::dreamcast {
namespace {

constexpr size_t kPiece = 32, kLargest = 2u << 20;

// What a program for this console is full of, and noise is not: `mov.l @(disp, pc), Rn` whose literal is an address of main memory or of the hardware. In pieces of 32 bytes that lie elsewhere the instruction meets the
// wrong literal. Counted at the start of the file, where the code is.
size_t literals_with_addresses(const std::vector<uint8_t>& bytes) {
    constexpr size_t kLooked = 512 << 10;
    const auto half = [&](size_t at) { return uint32_t(bytes[at] | bytes[at + 1] << 8); };
    size_t count = 0;
    for (size_t at = 0; at + 2 <= std::min(bytes.size(), kLooked); at += 2) {
        const uint32_t op = half(at);
        const size_t literal = (at & ~size_t(3)) + 4 + (op & 0xFF) * 4;
        if (op >> 12 != 0xD || literal + 4 > bytes.size()) continue;
        const uint32_t value = half(literal) | half(literal + 2) << 16, view = value >> 29, area = value & 0x1FFFFFFF;
        count += (view == 0 || view == 4 || view == 5) && ((area >= 0x0C000000 && area < 0x0D000000) || (area >= 0x005F6800 && area < 0x00800000));
    }
    return count;
}

}  // namespace

std::vector<uint8_t> unscramble(const std::vector<uint8_t>& stored) {
    std::vector<uint8_t> program(stored.size());
    uint32_t seed = uint32_t(stored.size() & 0xFFFF);
    size_t at = 0;                                                 // in both: the parts follow each other, each is mixed within itself
    std::vector<uint32_t> places;
    for (size_t part = kLargest; part >= kPiece; part /= 2) {
        while (stored.size() - at >= part) {
            places.resize(part / kPiece);
            for (uint32_t i = 0; i < places.size(); ++i) places[i] = i;
            size_t from = at;
            for (uint32_t i = uint32_t(places.size()); i-- > 0;) {
                seed = (seed * 2109 + 9273) & 0x7FFF;
                const uint32_t other = ((seed + 0xC000) & 0xFFFF) * i >> 16;
                std::swap(places[i], places[other]);
                std::memcpy(program.data() + at + places[i] * kPiece, stored.data() + from, kPiece);
                from += kPiece;
            }
            at += part;
        }
    }
    std::copy(stored.begin() + std::ptrdiff_t(at), stored.end(), program.begin() + std::ptrdiff_t(at));      // less than a piece: as it is
    return program;
}

void finish_boot_file(std::vector<uint8_t> stored, bool cd, BootOrder order, BootFile* out) {
    out->was_scrambled = order == BootOrder::scrambled || (order == BootOrder::by_disc && cd);
    if (out->was_scrambled) {
        std::vector<uint8_t> program = unscramble(stored);
        if (order == BootOrder::by_disc) {
            const size_t as_stored = literals_with_addresses(stored), ordered = literals_with_addresses(program);
            if (as_stored >= 16 && as_stored > ordered * 2) {
                nue_log_write(NUE_LOG_WARN, "dreamcast.loader", nullptr, 0, "the boot file of this CD is not scrambled (%u addresses in its literals, %u after the console's ordering): a console would not run it. It is taken as it is", unsigned(as_stored), unsigned(ordered));
                out->was_scrambled = false;
            }
        }
        if (out->was_scrambled) stored = std::move(program);
    }
    out->bytes = std::move(stored);
    out->hash = sh::code_hash(out->bytes.data(), uint32_t(out->bytes.size()));
}

}  // namespace nue::legacy::dreamcast
