// Word lengths: how finely the lines of each zone are quantised, 0 to 7. Four modes; the zones that a mode leaves out are filled in one of four ways.
#include "block.hpp"
#include "shapes.hpp"
#include "tables.hpp"
#include <algorithm>

namespace nue::legacy::atrac::plus {
namespace {
struct Extent {
    uint32_t coded = 0;                                 // zones that have a word length of their own
    uint32_t rest = 0;                                  // the others: 1 zero, 2 one (the second channel has a bit for each), 3 one up to a border and zero above it
    uint32_t border = 0;
};

bool read_extent(BitReader& in, uint32_t zones, uint32_t ch, Extent& out) {
    out.rest = in.take(2);
    out.coded = out.rest != 0 ? in.take(5) : zones;
    if (out.coded > zones) return false;
    if (out.rest == 3) {
        const uint32_t distance = in.take(2) + 2 * ch + 1;                      // from the coded zones upwards in the second channel, from the top downwards in the first
        out.border = ch != 0 ? std::min(out.coded + distance, zones) : zones - std::min(distance, zones);
    }
    return true;
}

using Lengths = std::array<uint8_t, kZones>;

void put(uint8_t& out, int32_t value) { out = static_cast<uint8_t>(value & 7); }

// Mode 1. The first channel: some in full, the others as a few bits above a least value.
bool read_plain(BitReader& in, uint32_t coded, Lengths& out) {
    const uint32_t in_full = in.take(5);
    if (in_full > coded) return false;
    const uint32_t bits = in.take(2);
    const int32_t least = static_cast<int32_t>(in.take(3));
    for (uint32_t zone = 0; zone < coded; ++zone) {
        if (zone < in_full) out[zone] = static_cast<uint8_t>(in.take(3));
        else put(out[zone], least + static_cast<int32_t>(in.take(bits)));
    }
    return true;
}

// Mode 2. The first channel: a shape, and what differs from it, one by one or in pairs that a bit can leave out.
void read_shaped(BitReader& in, uint32_t coded, Lengths& out) {
    const bool pairs = in.flag();
    const PrefixCode& code = codes().word_length[in.take(1)];
    const uint32_t start = in.take(3);
    const auto& shape = kWordLengthShapes[start][in.take(4)];
    bool differs = true;
    for (uint32_t zone = 0; zone < coded; ++zone) {
        if (pairs && zone % 2 == 0) differs = zone + 1 == coded || !in.flag();
        const int32_t expected = static_cast<int32_t>(start) - below_start(shape, zone);
        put(out[zone], expected + (differs ? static_cast<int32_t>(code.read(in)) : 0));
    }
}
}  // namespace

bool read_word_lengths(BitReader& in, Block& block, uint32_t ch) {
    Lengths& out = block.channel[ch].word_length;
    const Lengths& first = block.channel[0].word_length;
    out.fill(0);

    const uint32_t mode = in.take(2);
    if (mode == 0) {
        for (uint32_t zone = 0; zone < block.zones; ++zone) out[zone] = static_cast<uint8_t>(in.take(3));
        return true;
    }
    const uint32_t weights = mode == 3 || (mode == 1 && ch == 0) ? in.take(2) : 0;
    Extent extent;
    if (!read_extent(in, block.zones, ch, extent)) return false;

    if (extent.coded != 0) {
        if (mode == 3) {                                                        // each from the one below it
            const PrefixCode& code = codes().word_length[in.take(2)];
            out[0] = static_cast<uint8_t>(in.take(3));
            for (uint32_t zone = 1; zone < extent.coded; ++zone) put(out[zone], out[zone - 1] + static_cast<int32_t>(code.read(in)));
        } else if (ch == 0) {
            if (mode == 2) read_shaped(in, extent.coded, out);
            else if (!read_plain(in, extent.coded, out)) return false;
        } else {                                                                // against the first channel: the lengths themselves, or how they go up and down
            const PrefixCode& code = codes().word_length[in.take(2)];
            for (uint32_t zone = 0; zone < extent.coded; ++zone) {
                const int32_t shift = mode == 2 && zone != 0 ? out[zone - 1] - first[zone - 1] : 0;
                put(out[zone], first[zone] + shift + static_cast<int32_t>(code.read(in)));
            }
        }
    }

    for (uint32_t zone = extent.coded; zone < block.zones; ++zone) {
        if (extent.rest == 2) out[zone] = ch != 0 ? static_cast<uint8_t>(in.take(1)) : 1;
        else if (extent.rest == 3) out[zone] = zone < extent.border ? 1 : 0;
    }

    if (weights != 0) {
        const auto& weight = kWordLengthWeights[3 * ch + weights - 1];
        for (uint32_t zone = 0; zone < block.zones; ++zone) {
            const int32_t length = out[zone] + weight[zone];
            if (length < 0 || length > 7) return false;
            out[zone] = static_cast<uint8_t>(length);
        }
    }
    return true;
}

}  // namespace nue::legacy::atrac::plus
