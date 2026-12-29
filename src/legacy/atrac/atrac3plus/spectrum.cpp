// The lines themselves: which code table each zone uses, and the numbers.
#include "block.hpp"
#include "shapes.hpp"
#include "tables.hpp"
#include <algorithm>

namespace nue::legacy::atrac::plus {
namespace {
void read_zone(BitReader& in, const Book& book, int16_t* out, uint32_t count) {
    const uint32_t mask = (1u << book.bits) - 1;
    for (uint32_t at = 0; at < count;) {
        if (book.group != 1 && !in.flag()) {                                    // a group of zeros
            at += book.group * book.values;
            continue;
        }
        for (uint32_t symbol = 0; symbol < book.group; ++symbol) {
            uint32_t word = book.code->read(in);
            for (uint32_t value = 0; value < book.values; ++value, ++at, word >>= book.bits) {
                int32_t line = static_cast<int32_t>(word & mask);
                if (book.is_signed) line = signed_bits(word, book.bits);
                else if (line != 0 && in.flag()) line = -line;
                out[at] = static_cast<int16_t>(line);
            }
        }
    }
}
}  // namespace

bool read_code_tables(BitReader& in, Block& block, uint32_t ch, bool all_tables) {
    Channel& own = block.channel[ch];
    const Channel& first = block.channel[0];
    own.table.fill(0);
    own.second_set = in.flag();
    const uint32_t mode = in.take(2);
    if (mode == 3 && ch == 0) return true;                                      // there is no channel to refer to: table 0 everywhere
    const uint32_t coded = in.flag() ? in.take(5) : block.used_zones;
    if (coded > block.used_zones) return false;

    const uint32_t mask = all_tables ? 7 : 3;
    const auto& code = codes().code_table;
    uint32_t last = 0;                                                          // the last table told, over empty zones
    for (uint32_t zone = 0; zone < coded; ++zone) {
        if (own.word_length[zone] == 0) {
            if (ch != 0 && first.word_length[zone] != 0) own.table[zone] = static_cast<uint8_t>(in.take(1));
            continue;
        }
        uint32_t table = 0;
        switch (mode) {
        case 0: table = in.take(all_tables ? 3 : 2); break;
        case 1: table = code[all_tables ? 1 : 0].read(in); break;
        case 2: table = zone == 0 ? code[all_tables ? 1 : 0].read(in) : (last + code[all_tables ? 2 : 0].read(in)) & mask; break;
        default: table = (first.table[zone] + code[all_tables ? 3 : 0].read(in)) & mask; break;
        }
        own.table[zone] = static_cast<uint8_t>(table);
        last = table;
    }
    return true;
}

void read_spectrum(BitReader& in, Block& block, uint32_t ch, bool all_tables) {
    Channel& own = block.channel[ch];
    const Channel& first = block.channel[0];
    own.line.fill(0);
    own.noise.fill(kNoiseOff);

    for (uint32_t zone = 0; zone < block.used_zones; ++zone) {
        const uint32_t begin = kZoneEdge[zone], count = kZoneEdge[zone + 1] - begin, word_length = own.word_length[zone];
        if (word_length != 0) {
            const uint32_t table = all_tables ? own.table[zone] : kShortTables[own.second_set ? 1 : 0][word_length - 1][own.table[zone]];
            read_zone(in, book(own.second_set, table, word_length), &own.line[begin], count);
        } else if (ch != 0 && first.word_length[zone] != 0 && own.table[zone] == 0) {
            // The same lines as in the first channel, with a scale factor of its own.
            std::copy_n(&first.line[begin], count, &own.line[begin]);
            own.word_length[zone] = first.word_length[zone];
        }
    }
    if (block.used_zones > 2) {                                                 // the two lowest zones never get noise
        for (uint32_t group = 0; group <= kNoiseGroup[block.coded_bands - 1]; ++group) own.noise[group] = static_cast<uint8_t>(in.take(4));
    }
}

}  // namespace nue::legacy::atrac::plus
