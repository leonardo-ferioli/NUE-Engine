// Writes the gain control of ATRAC3plus in any of its modes, so that a decoder has to find the curves that stand in a block.
#pragma once
#include "atrac3plus/block.hpp"
#include "plus_codes.hpp"
#include <array>
#include <bit>

namespace atrac_test {
namespace plus = nue::legacy::atrac::plus;

struct GainMode {
    uint32_t told = 16;                                 // bands with curves of their own
    uint32_t meant = 0;                                 // the last of them is good up to here; 0: nothing is said about that
    uint32_t counts = 0, levels = 0, places = 0;
    uint32_t count_bits = 3, count_least = 0, level_bits = 3, level_least = 0, place_bits = 4, place_least = 0;     // mode 3 of the first channel
    bool apart = false;                                 // where a bit can say "like the first channel": do not say so even if it is
};

inline bool put_gain(BitWriter& out, const plus::Block& block, uint32_t ch, const GainMode& how) {
    const auto &own = block.channel[ch].gain, &first = block.channel[0].gain;
    const auto& code = plus_codes::gain();
    const auto points_of = [](const nue::legacy::atrac::GainCurve& curve) { return curve.points; };
    bool right = true;
    out.flag(true);
    out.put(how.told - 1, 4);
    out.flag(how.meant != 0);
    if (how.meant != 0) out.put(how.meant - 1, 4);

    const auto in_bits = [&](uint32_t value, uint32_t least, uint32_t bits) {
        right &= value >= least && (value - least) >> bits == 0;
        out.put((value - least) & ((1u << bits) - 1), bits);
    };

    out.put(how.counts, 2);
    if (how.counts == 3 && ch == 0) {
        out.put(how.count_bits, 2);
        out.put(how.count_least, 3);
    }
    for (uint32_t band = 0; band < how.told; ++band) {
        const uint32_t points = own[band].points;
        if (how.counts == 0) out.put(points, 3);
        else if (how.counts == 1 || (how.counts == 2 && ch == 0 && band == 0)) right &= code[0].put(out, points);
        else if (how.counts == 2) right &= code[1].put(out, (points - points_of(ch != 0 ? first[band] : own[band - 1])) & 7);
        else if (ch == 0) in_bits(points, how.count_least, how.count_bits);
        else right &= points == points_of(first[band]);
    }

    out.put(how.levels, 2);
    if (how.levels == 3 && ch == 0) {
        out.put(how.level_bits, 2);
        out.put(how.level_least, 4);
    }
    for (uint32_t band = 0; band < how.told; ++band) {
        const auto& curve = own[band];
        if (curve.points == 0) continue;
        const auto elsewhere = [&](const nue::legacy::atrac::GainCurve& other, uint32_t point) -> uint32_t { return point < other.points ? other.level[point] : 7; };
        bool as_first = !how.apart;
        for (uint32_t point = 0; point < curve.points; ++point) as_first &= curve.level[point] == elsewhere(first[band], point);
        bool steps = (how.levels == 1 && ch == 0) || (how.levels == 2 && ch == 0 && band == 0);
        if (how.levels == 2 && ch != 0) {
            steps = !as_first;
            out.flag(steps);
        }
        for (uint32_t point = 0; point < curve.points; ++point) {
            const uint32_t level = curve.level[point];
            if (steps) right &= point == 0 ? code[2].put(out, level) : code[3].put(out, (level - curve.level[point - 1]) & 15);
            else if (how.levels == 0) out.put(level, 4);
            else if (how.levels == 1) right &= code[5].put(out, (level - elsewhere(first[band], point)) & 15);
            else if (how.levels == 2 && ch == 0) right &= code[4].put(out, (level - elsewhere(own[band - 1], point)) & 15);
            else if (how.levels == 3 && ch == 0) in_bits(level, how.level_least, how.level_bits);
            else right &= level == elsewhere(first[band], point);
        }
    }

    out.put(how.places, 2);
    if (how.places == 3 && ch == 0) {
        out.put(how.place_bits - 1, 2);
        out.put(how.place_least, 5);
    }
    for (uint32_t band = 0; band < how.told; ++band) {
        const auto& curve = own[band];
        if (curve.points == 0) continue;
        const auto in_full = [&](uint32_t point) {      // as few bits as the places left need
            const uint32_t last = point != 0 ? curve.place[point - 1] : 0, place = curve.place[point];
            if (last < 15) out.put(place, 5);
            else if (last < 30) out.put(place - last - 1, static_cast<uint32_t>(std::bit_width(30 - last)));
            else right &= place == 31;                  // nothing else is left
        };
        const auto distance = [&](uint32_t point) {
            const bool rises = curve.level[point] > curve.level[point - 1];
            right &= code[rises ? 9 : 7].put(out, static_cast<uint32_t>(curve.place[point] - curve.place[point - 1]));
        };
        const auto against = [&](uint32_t which, const nue::legacy::atrac::GainCurve& other, uint32_t point) {
            right &= code[which].put(out, static_cast<uint32_t>(curve.place[point] - (point < other.points ? other.place[point] : 0)) & 31);
        };
        bool as_first = !how.apart && curve.points <= first[band].points;
        for (uint32_t point = 0; point < curve.points; ++point) as_first &= curve.place[point] == first[band].place[point];
        if (how.places == 2 && ch != 0 && curve.points <= first[band].points) out.flag(!as_first);
        for (uint32_t point = 0; point < curve.points; ++point) {
            const uint32_t place = curve.place[point];
            const bool rises = point != 0 && curve.level[point] > curve.level[point - 1];
            if (how.places == 0) {
                in_full(point);
            } else if (how.places == 1 && ch != 0) {
                if (point != 0 && point >= first[band].points) {
                    distance(point);
                } else if (rises) {
                    const bool copied = !how.apart && place == first[band].place[point];
                    out.flag(!copied);
                    if (!copied) in_full(point);
                } else {
                    against(10, first[band], point);
                }
            } else if (how.places == 2 && ch == 0) {
                if (band == 0) in_full(point);
                else if (point != 0 && point >= own[band - 1].points) distance(point);
                else against(rises ? 8 : 6, own[band - 1], point);
            } else if (how.places == 3 && ch == 0) {
                in_bits(place, how.place_least + point, how.place_bits);
            } else if (how.places == 3) {
                if (point >= first[band].points) in_full(point);
                else right &= place == first[band].place[point];
            } else if (how.places == 1 || !as_first) {
                if (point == 0) out.put(place, 5);
                else distance(point);
            }
        }
    }
    return right;
}

}  // namespace atrac_test
