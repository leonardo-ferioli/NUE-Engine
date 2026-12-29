// The sound units of ATRAC3: every selector with codes of both kinds, peaks, gain control, and units that cannot be.
#include "nue_test.h"
#include "three_writer.hpp"

using namespace atrac_test;
using nue::legacy::atrac::BitReader;

namespace {
constexpr int32_t kMost[8] = {0, 1, 2, 3, 4, 7, 15, 31};

bool read(const BitWriter& bits, three::SoundUnit& unit) {
    const auto bytes = bits.bytes(bits.size() / 8 + 8);
    BitReader in(bytes);
    return three::read_sound_unit(in, 6, 0x28, unit) && in.left() == bytes.size() * 8 - bits.size();
}
// The lines that a unit stands for.
std::vector<double> lines_of(const ThreeUnit& unit) {
    std::vector<double> out(three::kLines, 0.0);
    for (uint32_t zone = 0; zone < unit.zones; ++zone)
        for (uint32_t i = kThreeZones[zone]; unit.selector[zone] != 0 && i < kThreeZones[zone + 1]; ++i)
            out[i] += unit.mantissa[i] * three_scale(unit.scale_factor[zone]) * three_quantum(unit.selector[zone]);
    for (const ThreePeaks& list : unit.peaks)
        for (const ThreePeak& peak : list.peaks)
            for (uint32_t i = 0; i < list.width && peak.line + i < three::kLines; ++i)
                out[peak.line + i] += peak.mantissas[i] * three_scale(peak.scale_factor) * three_quantum(list.selector);
    return out;
}
bool same(const std::vector<double>& wanted, const three::SoundUnit& unit) {
    double worst = 0;
    for (uint32_t i = 0; i < three::kLines; ++i) worst = std::max(worst, std::abs(wanted[i] - static_cast<double>(unit.line[i])) / (1e-3 + std::abs(wanted[i])));
    return worst < 1e-5;
}

TEST_CASE(every_selector) {
    Dice dice(31);
    three::SoundUnit found;
    for (uint32_t selector = 1; selector < 8; ++selector) {
        for (uint32_t fixed_length = 0; fixed_length < 2; ++fixed_length) {
            for (uint32_t zones : {32u, 30u, 1u}) {
                ThreeUnit unit;
                unit.zones = zones;
                unit.fixed_length = fixed_length != 0;
                for (uint32_t zone = 0; zone < zones; ++zone) {
                    unit.selector[zone] = zone % 5 == 4 ? 0 : selector;
                    unit.scale_factor[zone] = dice.below(64);
                }
                for (int32_t& mantissa : unit.mantissa) mantissa = dice.from(-kMost[selector], kMost[selector]);
                BitWriter bits;
                CHECK(put_unit(bits, unit));
                CHECK(read(bits, found));
                CHECK(same(lines_of(unit), found));
                CHECK_EQ(found.bands, zones == 32 ? 4u : zones == 30 ? 3u : 1u);
            }
        }
    }
}

TEST_CASE(peaks) {
    Dice dice(32);
    three::SoundUnit found;
    for (uint32_t selector = 2; selector < 8; ++selector) {
        for (uint32_t lengths : {0u, 1u, 3u}) {
            ThreeUnit unit;
            unit.zones = 1;                             // peaks reach above the zones
            unit.peak_lengths = lengths;
            for (uint32_t l = 0; l < 3; ++l) {
                ThreePeaks list;
                list.selector = selector;
                list.width = 1 + dice.below(8);
                list.fixed_length = l % 2 != 0;
                for (uint32_t quarter = 0; quarter < 16; ++quarter) {
                    if (quarter / 4 == l) continue;     // a band without any
                    for (uint32_t i = dice.below(3); i-- > 0;) {
                        ThreePeak peak;
                        peak.scale_factor = dice.below(64);
                        peak.line = quarter * 64 + dice.below(64);
                        for (uint32_t j = 0; j < 8; ++j) peak.mantissas.push_back(dice.from(-kMost[selector], kMost[selector]));
                        list.peaks.push_back(peak);
                    }
                }
                ThreePeak last;                         // cut off at the last line there is
                last.line = 1021;
                last.scale_factor = 20;
                last.mantissas.assign(8, 1);
                list.peaks.push_back(last);
                unit.peaks.push_back(list);
            }
            BitWriter bits;
            CHECK(put_unit(bits, unit));
            CHECK(read(bits, found));
            CHECK(same(lines_of(unit), found));
            CHECK_EQ(found.bands, 4u);
        }
    }
}

TEST_CASE(gain_points) {
    ThreeUnit unit;
    unit.bands = 3;
    unit.zones = 1;
    unit.gain[0].points = 7;
    for (uint32_t i = 0; i < 7; ++i) unit.gain[0].level[i] = static_cast<uint8_t>(i * 2 + 1), unit.gain[0].place[i] = static_cast<uint8_t>(i * 5 + 1);
    unit.gain[2].points = 1;
    unit.gain[2].level[0] = 15;
    unit.gain[2].place[0] = 31;
    BitWriter bits;
    CHECK(put_unit(bits, unit));
    three::SoundUnit found;
    found.gain[3].points = 5;                           // of an earlier frame
    CHECK(read(bits, found));
    CHECK_EQ(found.gain[0].points, 7u);
    CHECK_EQ(found.gain[1].points, 0u);
    CHECK_EQ(found.gain[2].points, 1u);
    CHECK_EQ(found.gain[3].points, 0u);
    CHECK(found.gain[0].level == unit.gain[0].level);
    CHECK(found.gain[0].place == unit.gain[0].place);
    CHECK_EQ(found.gain[2].level[0], 15);
    CHECK_EQ(found.gain[2].place[0], 31);

    unit.gain[0].place[3] = unit.gain[0].place[2];      // two at one place
    BitWriter twice;
    CHECK(put_unit(twice, unit));
    CHECK(!read(twice, found));
}

TEST_CASE(units_that_cannot_be) {
    three::SoundUnit found;
    const auto unit = [](uint32_t mark, uint32_t lists, uint32_t lengths, uint32_t selector) {
        BitWriter bits;
        bits.put(mark, 6), bits.put(0, 2), bits.put(0, 3), bits.put(lists, 5);
        if (lists != 0) bits.put(lengths, 2), bits.put(1, 1), bits.put(0, 3), bits.put(selector, 3), bits.put(0, 12);
        bits.put(0, 5), bits.put(0, 1), bits.put(0, 3);
        return bits;
    };
    CHECK(read(unit(0x28, 0, 0, 0), found));
    CHECK(!read(unit(0x29, 0, 0, 0), found));           // does not begin like one
    CHECK(read(unit(0x28, 1, 0, 2), found));
    CHECK(!read(unit(0x28, 1, 2, 2), found));           // lengths of a kind that there is not
    CHECK(!read(unit(0x28, 1, 0, 1), found));           // a selector that peaks do not have
    BitWriter many;                                     // 7 peaks in each of 16 quarters
    many.put(0x28, 6), many.put(3, 2), many.put(0, 12), many.put(1, 5), many.put(0, 2), many.put(15, 4), many.put(0, 3), many.put(2, 3);
    for (uint32_t quarter = 0; quarter < 16; ++quarter) {
        many.put(7, 3);
        for (uint32_t i = 0; i < 7; ++i) many.put(0, 13);
    }
    many.put(0, 9);
    CHECK(!read(many, found));
}
}  // namespace

TEST_MAIN_BEGIN
RUN(every_selector);
RUN(peaks);
RUN(gain_points);
RUN(units_that_cannot_be);
TEST_MAIN_END
