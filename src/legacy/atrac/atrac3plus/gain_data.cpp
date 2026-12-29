// Gain control points of ATRAC3plus: how many each band has, their levels and their places, each of the three in one of four modes. The numbers are told against the point before, the
// same point in the band below, or the same point in the first channel.
#include "block.hpp"
#include "tables.hpp"
#include <bit>

namespace nue::legacy::atrac::plus {
namespace {
using Curves = std::array<GainCurve, kBands>;

// What the codes of gain control are for.
enum : uint32_t {
    kCount, kCountChange, kFirstLevel, kLevelStep, kLevelFromBand, kLevelFromChannel,
    kFallFromBand, kFallDistance, kRiseFromBand, kRiseDistance, kPlaceFromChannel
};
uint32_t code(BitReader& in, uint32_t which) { return codes().gain[which].read(in); }

bool read_counts(BitReader& in, uint32_t bands, uint32_t ch, const Curves& first, Curves& out) {
    const uint32_t mode = in.take(2);
    uint32_t bits = 3, least = 0;
    if (mode == 3 && ch == 0) {
        bits = in.take(2);
        least = in.take(3);
    }
    for (uint32_t band = 0; band < bands; ++band) {
        uint32_t& points = out[band].points;
        if (mode == 0 || (mode == 3 && ch == 0)) points = least + in.take(bits);
        else if (mode == 1 || (ch == 0 && band == 0)) points = code(in, kCount);
        else if (mode == 2) points = ((ch != 0 ? first[band].points : out[band - 1].points) + code(in, kCountChange)) & 7;
        else points = first[band].points;
        if (points > 7) return false;
    }
    return true;
}

// The level that a point is told against: that of the same point elsewhere, or 7 if there is none.
uint32_t level_of(const GainCurve& other, uint32_t point) { return point < other.points ? other.level[point] : 7; }

void read_level_steps(BitReader& in, GainCurve& out) {
    for (uint32_t point = 0; point < out.points; ++point)
        out.level[point] = static_cast<uint8_t>(point == 0 ? code(in, kFirstLevel) : (out.level[point - 1] + code(in, kLevelStep)) & 15);
}

bool read_levels(BitReader& in, uint32_t bands, uint32_t ch, const Curves& first, Curves& out) {
    const uint32_t mode = in.take(2);
    uint32_t bits = 4, least = 0;
    if (mode == 3 && ch == 0) {
        bits = in.take(2);
        least = in.take(4);
    }
    for (uint32_t band = 0; band < bands; ++band) {
        GainCurve& own = out[band];
        if (own.points == 0) continue;
        if ((mode == 1 && ch == 0) || (mode == 2 && (ch != 0 ? in.flag() : band == 0))) {
            read_level_steps(in, own);
            continue;
        }
        for (uint32_t point = 0; point < own.points; ++point) {
            uint32_t level;
            if (mode == 0 || (mode == 3 && ch == 0)) level = least + in.take(bits);
            else if (mode == 1) level = (level_of(first[band], point) + code(in, kLevelFromChannel)) & 15;
            else if (ch == 0) level = (level_of(out[band - 1], point) + code(in, kLevelFromBand)) & 15;
            else level = level_of(first[band], point);
            if (level > 15) return false;
            own.level[point] = static_cast<uint8_t>(level);
        }
    }
    return true;
}

// A place in as many bits as are needed above the place before it.
uint32_t read_place(BitReader& in, const GainCurve& own, uint32_t point) {
    const uint32_t last = point != 0 ? own.place[point - 1] : 0;
    if (last < 15) return in.take(5);
    if (last >= 30) return 31;
    return last + 1 + in.take(static_cast<uint32_t>(std::bit_width(30 - last)));
}
bool rises(const GainCurve& own, uint32_t point) { return own.level[point] > own.level[point - 1]; }
uint32_t read_distance(BitReader& in, const GainCurve& own, uint32_t point) {
    return own.place[point - 1] + code(in, rises(own, point) ? kRiseDistance : kFallDistance);
}

uint32_t read_place_from_channel(BitReader& in, const GainCurve& own, const GainCurve& first, uint32_t point) {
    if (point != 0 && point >= first.points) return read_distance(in, own, point);
    if (point != 0 && rises(own, point)) return in.flag() ? read_place(in, own, point) : first.place[point];
    return ((first.points != 0 ? first.place[point] : 0u) + code(in, kPlaceFromChannel)) & 31;
}
uint32_t read_place_from_band(BitReader& in, const GainCurve& own, const GainCurve& below, uint32_t point) {
    if (point != 0 && point >= below.points) return read_distance(in, own, point);
    const uint32_t which = point != 0 && rises(own, point) ? kRiseFromBand : kFallFromBand;
    return ((below.points != 0 ? below.place[point] : 0u) + code(in, which)) & 31;
}

bool read_places(BitReader& in, uint32_t bands, uint32_t ch, const Curves& first, Curves& out) {
    const uint32_t mode = in.take(2);
    uint32_t bits = 0, least = 0;
    if (mode == 3 && ch == 0) {
        bits = in.take(2) + 1;
        least = in.take(5);
    }
    for (uint32_t band = 0; band < bands; ++band) {
        GainCurve& own = out[band];
        if (own.points == 0) continue;
        // Mode 2 of the second channel: a whole curve at the first one's places, if a bit does not say otherwise; more points than there cannot be meant that way.
        const bool alike = ch != 0 && mode == 2 && own.points <= first[band].points && !in.flag();
        for (uint32_t point = 0; point < own.points; ++point) {
            uint32_t place;
            if (mode == 0 || (mode == 2 && ch == 0 && band == 0)) place = read_place(in, own, point);
            else if (mode == 1 && ch != 0) place = read_place_from_channel(in, own, first[band], point);
            else if (mode == 2 && ch == 0) place = read_place_from_band(in, own, out[band - 1], point);
            else if (mode == 3 && ch == 0) place = least + point + in.take(bits);
            else if (mode == 3) place = point < first[band].points ? first[band].place[point] : read_place(in, own, point);
            else if (alike) place = first[band].place[point];
            else place = point == 0 ? in.take(5) : read_distance(in, own, point);
            if (place > 31 || (point != 0 && place <= own.place[point - 1])) return false;
            own.place[point] = static_cast<uint8_t>(place);
        }
    }
    return true;
}
}  // namespace

bool read_gain(BitReader& in, Block& block, uint32_t ch) {
    Curves& out = block.channel[ch].gain;
    const Curves& first = block.channel[0].gain;
    out.fill({});
    if (!in.flag()) return true;
    const uint32_t told = in.take(4) + 1, meant = in.flag() ? in.take(4) + 1 : told;
    if (!read_counts(in, told, ch, first, out) || !read_levels(in, told, ch, first, out) || !read_places(in, told, ch, first, out)) return false;
    for (uint32_t band = told; band < meant; ++band) out[band] = out[told - 1];   // the highest curve told is good for the bands above it
    return true;
}

}  // namespace nue::legacy::atrac::plus
