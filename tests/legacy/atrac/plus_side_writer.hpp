// Writes word lengths, scale factors and code tables of ATRAC3plus so that a decoder has to find the values that stand in a block. Every function takes the coding mode and its
// parameters; it answers false if that mode cannot say those values.
#pragma once
#include "atrac3plus/block.hpp"
#include "atrac3plus/shapes.hpp"
#include "plus_codes.hpp"
#include <algorithm>
#include <array>

namespace atrac_test {
namespace plus = nue::legacy::atrac::plus;
using Row = std::array<int32_t, plus::kZones>;

// The start value and what a shape takes off it, zone by zone.
template <size_t N>
int32_t on_shape(int32_t start, const int8_t (&shape)[N], uint32_t zone) { return zone < 3 ? start : start - shape[zone < 27 ? zone / 3 - 1 : 8]; }

struct LengthMode {
    uint32_t mode = 0, code = 0;
    uint32_t weights = 0;                               // mode 3, and mode 1 of the first channel
    uint32_t rest = 0, coded = 0, distance = 0;         // what the zones from `coded` on get; distance: 0 to 3
    uint32_t in_full = 0, least = 0, bits = 0;          // mode 1 of the first channel
    uint32_t start = 0, shape = 0;                      // mode 2 of the first channel
    bool pairs = false;
};
inline uint32_t border_of(const LengthMode& how, uint32_t zones, uint32_t ch) {         // rest 3: below it the zones have length 1
    if (ch != 0) return std::min(zones, how.coded + how.distance + 3);
    return zones > how.distance + 1 ? zones - how.distance - 1 : 0;
}

inline bool put_word_lengths(BitWriter& out, const plus::Block& block, uint32_t ch, const LengthMode& how) {
    const auto &own = block.channel[ch].word_length, &first = block.channel[0].word_length;
    out.put(how.mode, 2);
    if (how.mode == 0) {
        for (uint32_t zone = 0; zone < block.zones; ++zone) out.put(own[zone], 3);
        return true;
    }
    const bool weighted = how.mode == 3 || (how.mode == 1 && ch == 0);
    if (weighted) out.put(how.weights, 2);
    out.put(how.rest, 2);
    const uint32_t coded = how.rest != 0 ? how.coded : block.zones;
    if (how.rest != 0) out.put(coded, 5);
    if (how.rest == 3) out.put(how.distance, 2);

    Row raw{};
    for (uint32_t zone = 0; zone < block.zones; ++zone) {
        raw[zone] = own[zone] - (weighted && how.weights != 0 ? plus::kWordLengthWeights[3 * ch + how.weights - 1][zone] : 0);
        if (raw[zone] < 0 || raw[zone] > 7 || own[zone] > 7) return false;
    }
    bool right = true;
    if (coded != 0) {
        const CodeWriter& code = plus_codes::word_length()[how.code];
        const auto change = [&](int32_t by) { right &= code.put(out, static_cast<uint32_t>(by & 7)); };
        if (how.mode == 3) {
            out.put(how.code, 2);
            out.put(static_cast<uint32_t>(raw[0]), 3);
            for (uint32_t zone = 1; zone < coded; ++zone) change(raw[zone] - raw[zone - 1]);
        } else if (ch != 0) {
            out.put(how.code, 2);
            for (uint32_t zone = 0; zone < coded; ++zone) change(raw[zone] - first[zone] - (how.mode == 2 && zone != 0 ? raw[zone - 1] - first[zone - 1] : 0));
        } else if (how.mode == 1) {
            out.put(how.in_full, 5);
            out.put(how.bits, 2);
            out.put(how.least, 3);
            for (uint32_t zone = 0; zone < coded; ++zone) {
                const uint32_t above = static_cast<uint32_t>(raw[zone] - static_cast<int32_t>(how.least)) & 7;
                if (zone < how.in_full) out.put(static_cast<uint32_t>(raw[zone]), 3);
                else if (above >> how.bits != 0) return false;
                else out.put(above, how.bits);
            }
        } else {
            out.flag(how.pairs);
            out.put(how.code, 1);
            out.put(how.start, 3);
            out.put(how.shape, 4);
            Row by{};
            for (uint32_t zone = 0; zone < coded; ++zone) by[zone] = raw[zone] - on_shape(static_cast<int32_t>(how.start), plus::kWordLengthShapes[how.start][how.shape], zone);
            for (uint32_t zone = 0; zone < coded; ++zone) {
                if (how.pairs && zone % 2 == 0 && zone + 1 < coded) {
                    const bool as_shape = (by[zone] & 7) == 0 && (by[zone + 1] & 7) == 0;
                    out.flag(as_shape);
                    if (as_shape) {
                        ++zone;
                        continue;
                    }
                }
                change(by[zone]);
            }
        }
    }
    for (uint32_t zone = coded; zone < block.zones; ++zone) {
        if (how.rest == 2 && ch != 0) out.put(static_cast<uint32_t>(raw[zone]), 1);
        const int32_t given = how.rest == 2 ? (ch != 0 ? raw[zone] & 1 : 1) : how.rest == 3 && zone < border_of(how, block.zones, ch) ? 1 : 0;
        right &= raw[zone] == given;
    }
    return right;
}

struct FactorMode {
    uint32_t mode = 0, code = 0;
    uint32_t weights = 0;                               // modes 1 and 3 of the first channel; 3: against a shape
    uint32_t in_full = 0, bits = 0;                     // mode 1
    int32_t least = 0;
    uint32_t start = 0, shape = 0;
};

inline bool put_scale_factors(BitWriter& out, const plus::Block& block, uint32_t ch, const FactorMode& how) {
    const auto &own = block.channel[ch].scale_factor, &first = block.channel[0].scale_factor;
    const uint32_t used = block.used_zones;
    bool right = true;
    out.put(how.mode, 2);
    if (how.mode == 0) {
        for (uint32_t zone = 0; zone < used; ++zone) out.put(own[zone], 6);
        return true;
    }
    if (ch != 0) {
        if (how.mode == 3) return std::equal(own.begin(), own.begin() + used, first.begin());
        out.put(how.code, 2);
        for (uint32_t zone = 0; zone < used; ++zone) {
            const int32_t shift = how.mode == 2 && zone != 0 ? own[zone - 1] - first[zone - 1] : 0;
            right &= plus_codes::scale_factor()[how.code].put(out, static_cast<uint32_t>((own[zone] - first[zone] - shift) & 63));
        }
        return right;
    }

    // A difference from the shape in four bits, modulo 64.
    Row by{}, raw{};
    for (uint32_t zone = 0; zone < used; ++zone) {
        raw[zone] = own[zone] + (how.weights == 1 ? static_cast<int32_t>(zone / 2) : how.weights == 2 ? static_cast<int32_t>(zone / 3) : 0);
        if (raw[zone] > 63) return false;
        by[zone] = ((own[zone] - on_shape(static_cast<int32_t>(how.start), plus::kScaleFactorShapes[how.shape], zone) + 32) & 63) - 32;
    }
    const auto put_shape = [&] {
        out.put(how.start, 6);
        out.put(how.shape, 6);
    };
    const auto put_signed = [&](int32_t by_this) {
        right &= by_this >= -8 && by_this <= 7 && plus_codes::scale_factor()[4 + how.code].put(out, static_cast<uint32_t>(by_this & 15));
    };
    if (how.mode == 2) {
        out.put(how.code, 2);
        put_shape();
        for (uint32_t zone = 0; zone < used; ++zone) put_signed(by[zone]);
        return right;
    }
    out.put(how.weights, 2);
    if (how.mode == 3) {
        out.put(how.code, 2);
        if (how.weights == 3) {
            put_shape();
            if (by[0] < -8 || by[0] > 7) return false;
            out.put(static_cast<uint32_t>(by[0] + 8), 4);
            for (uint32_t zone = 1; zone < used; ++zone) put_signed(((by[zone] - by[zone - 1] + 32) & 63) - 32);
        } else {
            out.put(static_cast<uint32_t>(raw[0]), 6);
            for (uint32_t zone = 1; zone < used; ++zone) right &= plus_codes::scale_factor()[how.code].put(out, static_cast<uint32_t>((raw[zone] - raw[zone - 1]) & 63));
        }
        return right;
    }
    if (how.weights == 3) put_shape();
    out.put(how.in_full, 5);
    out.put(how.bits, how.weights == 3 ? 2 : 3);
    if (how.weights == 3) out.put(static_cast<uint32_t>(how.least + 7), 4);
    else out.put(static_cast<uint32_t>(how.least), 6);
    for (uint32_t zone = 0; zone < used; ++zone) {
        if (zone < how.in_full) {
            if (how.weights != 3) {
                out.put(static_cast<uint32_t>(raw[zone]), 6);
            } else {
                right &= by[zone] >= -7 && by[zone] <= 8;
                out.put(static_cast<uint32_t>(by[zone] + 7) & 15, 4);
            }
        } else {
            const int32_t above = (how.weights == 3 ? by[zone] : raw[zone]) - how.least;
            right &= above >= 0 && above < 1 << how.bits;
            out.put(static_cast<uint32_t>(above) & ((1u << how.bits) - 1), how.bits);
        }
    }
    for (uint32_t zone = used; how.weights == 3 && zone < how.in_full; ++zone) out.put(7, 4);   // told all the same
    return right;
}

struct TableMode {
    uint32_t mode = 0;
    bool counted = false;                               // only the first `coded` zones are told, the others have table 0
    uint32_t coded = 0;
};
inline bool put_code_tables(BitWriter& out, const plus::Block& block, uint32_t ch, bool all_tables, const TableMode& how) {
    const plus::Channel &own = block.channel[ch], &first = block.channel[0];
    out.flag(own.second_set);
    out.put(how.mode, 2);
    bool right = true;
    if (how.mode == 3 && ch == 0) {
        for (uint32_t zone = 0; zone < block.used_zones; ++zone) right &= own.table[zone] == 0;
        return right;
    }
    out.flag(how.counted);
    if (how.counted) out.put(how.coded, 5);
    const uint32_t coded = how.counted ? how.coded : block.used_zones, mask = all_tables ? 7 : 3;
    const auto& code = plus_codes::code_table();
    uint32_t last = 0;
    for (uint32_t zone = 0; zone < block.used_zones; ++zone) {
        const uint32_t table = own.table[zone];
        if (zone >= coded) {
            right &= table == 0;
        } else if (own.word_length[zone] == 0) {
            if (ch != 0 && first.word_length[zone] != 0) out.put(table, 1);
        } else {
            if (table > mask) return false;
            if (how.mode == 0) out.put(table, all_tables ? 3 : 2);
            else if (how.mode == 1 || (how.mode == 2 && zone == 0)) right &= code[all_tables ? 1 : 0].put(out, table);
            else if (how.mode == 2) right &= code[all_tables ? 2 : 0].put(out, (table - last) & mask);
            else right &= code[all_tables ? 3 : 0].put(out, (table - first.table[zone]) & mask);
            last = table;
        }
    }
    return right;
}

// The lines of a channel and its noise levels. A zone of the second channel without word length and with table 0 repeats the first channel's.
inline bool put_spectrum(BitWriter& out, const plus::Block& block, uint32_t ch, bool all_tables) {
    const plus::Channel& own = block.channel[ch];
    bool right = true;
    for (uint32_t zone = 0; zone < block.used_zones; ++zone) {
        const uint32_t length = own.word_length[zone];
        if (length == 0) continue;
        const uint32_t table = all_tables ? own.table[zone] : plus::kShortTables[own.second_set ? 1 : 0][length - 1][own.table[zone]];
        const plus_codes::Book book = plus_codes::book(own.second_set, table, length);
        const uint32_t step = book.group * book.values, mask = (1u << book.bits) - 1;
        for (uint32_t at = plus::kZoneEdge[zone]; at < plus::kZoneEdge[zone + 1]; at += step) {
            if (book.group != 1) {
                const bool any = std::any_of(&own.line[at], &own.line[at] + step, [](int16_t line) { return line != 0; });
                out.flag(any);
                if (!any) continue;
            }
            for (uint32_t i = 0; i < step; i += book.values) {
                uint32_t symbol = 0;
                for (uint32_t j = 0; j < book.values; ++j) {
                    const int32_t line = own.line[at + i + j];
                    symbol |= (static_cast<uint32_t>(book.is_signed || line >= 0 ? line : -line) & mask) << (j * book.bits);
                }
                right &= book.code->put(out, symbol);
                for (uint32_t j = 0; j < book.values && !book.is_signed; ++j)
                    if (own.line[at + i + j] != 0) out.flag(own.line[at + i + j] < 0);
            }
        }
    }
    if (block.used_zones > 2)
        for (uint32_t group = 0; group <= plus::kNoiseGroup[block.coded_bands - 1]; ++group) out.put(own.noise[group], 4);
    return right;
}

}  // namespace atrac_test
