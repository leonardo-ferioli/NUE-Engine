// Scale factors: how loud each zone is, 0 to 63, two decibels a step. Told only for the zones up to the last one that has lines in either channel of the block.
#include "block.hpp"
#include "shapes.hpp"
#include "tables.hpp"

namespace nue::legacy::atrac::plus {
namespace {
using Factors = std::array<uint8_t, kZones>;

void put(uint8_t& out, int32_t value) { out = static_cast<uint8_t>(value & 63); }

void read_shape(BitReader& in, uint32_t used, Factors& out) {
    const int32_t start = static_cast<int32_t>(in.take(6));
    const auto& shape = kScaleFactorShapes[in.take(6)];
    for (uint32_t zone = 0; zone < used; ++zone) put(out[zone], start - below_start(shape, zone));
}

// Mode 1: some in full, the others as a few bits above a least value; with weights 3 both are differences from a shape.
bool read_plain(BitReader& in, uint32_t used, bool shaped, Factors& out) {
    if (shaped) read_shape(in, used, out);
    const uint32_t in_full = in.take(5), bits = in.take(shaped ? 2 : 3);
    const int32_t least = shaped ? static_cast<int32_t>(in.take(4)) - 7 : static_cast<int32_t>(in.take(6));
    if (!shaped && (in_full > used || bits == 7)) return false;
    for (uint32_t zone = 0; zone < in_full; ++zone) {                           // the bits are there also for zones beyond the used ones
        if (shaped) put(out[zone], out[zone] + static_cast<int32_t>(in.take(4)) - 7);
        else out[zone] = static_cast<uint8_t>(in.take(6));
    }
    for (uint32_t zone = in_full; zone < used; ++zone) put(out[zone], out[zone] + least + static_cast<int32_t>(in.take(bits)));
    return true;
}

// Mode 3: each from the one below it; with weights 3 it is the distance from a shape that goes up and down like that.
void read_running(BitReader& in, uint32_t used, bool shaped, Factors& out) {
    const PrefixCode& code = codes().scale_factor[in.take(2) + (shaped ? 4 : 0)];
    if (shaped) {
        read_shape(in, used, out);
        int32_t distance = static_cast<int32_t>(in.take(4)) - 8;
        put(out[0], out[0] + distance);
        for (uint32_t zone = 1; zone < used; ++zone) {
            distance += signed_bits(code.read(in), 4);
            put(out[zone], out[zone] + distance);
        }
    } else {
        out[0] = static_cast<uint8_t>(in.take(6));
        for (uint32_t zone = 1; zone < used; ++zone) put(out[zone], out[zone - 1] + static_cast<int32_t>(code.read(in)));
    }
}

bool read_first(BitReader& in, uint32_t used, uint32_t mode, Factors& out) {
    if (mode == 2) {                                                            // a shape and signed differences from it
        const PrefixCode& code = codes().scale_factor[in.take(2) + 4];
        read_shape(in, used, out);
        for (uint32_t zone = 0; zone < used; ++zone) put(out[zone], out[zone] + signed_bits(code.read(in), 4));
        return true;
    }
    const uint32_t weights = in.take(2);
    if (mode == 3) read_running(in, used, weights == 3, out);
    else if (!read_plain(in, used, weights == 3, out)) return false;
    if (weights == 1 || weights == 2) {                                         // the encoder had added half or a third of the zone's number
        for (uint32_t zone = 0; zone < used; ++zone) {
            const uint32_t weight = zone / (weights + 1);
            if (out[zone] < weight) return false;
            out[zone] = static_cast<uint8_t>(out[zone] - weight);
        }
    }
    return true;
}

void read_second(BitReader& in, uint32_t used, uint32_t mode, const Factors& first, Factors& out) {
    if (mode == 3) {
        for (uint32_t zone = 0; zone < used; ++zone) out[zone] = first[zone];
        return;
    }
    const PrefixCode& code = codes().scale_factor[in.take(2)];
    for (uint32_t zone = 0; zone < used; ++zone) {                              // mode 1: against the first channel's; mode 2: against how they go up and down
        const int32_t shift = mode == 2 && zone != 0 ? out[zone - 1] - first[zone - 1] : 0;
        put(out[zone], first[zone] + shift + static_cast<int32_t>(code.read(in)));
    }
}
}  // namespace

bool read_scale_factors(BitReader& in, Block& block, uint32_t ch) {
    Factors& out = block.channel[ch].scale_factor;
    out.fill(0);
    const uint32_t mode = in.take(2), used = block.used_zones;
    if (mode == 0) {
        for (uint32_t zone = 0; zone < used; ++zone) out[zone] = static_cast<uint8_t>(in.take(6));
        return true;
    }
    if (ch == 0) return read_first(in, used, mode, out);
    read_second(in, used, mode, block.channel[0].scale_factor, out);
    return true;
}

}  // namespace nue::legacy::atrac::plus
