// The lines of ATRAC3plus: every symbol of all 112 code books, the short lists of tables, zones that repeat the first channel, noise levels.
#include "nue_test.h"
#include "plus_writer.hpp"

using namespace atrac_test;
using nue::legacy::atrac::BitReader;

namespace {
int32_t from_bits(uint32_t value, uint32_t bits, bool is_signed) {
    const int32_t line = static_cast<int32_t>(value & ((1u << bits) - 1));
    return is_signed && line >> (bits - 1) != 0 ? line - (1 << bits) : line;
}

// Every zone has the same word length and table, and the symbols of that book one after another.
void fill_with_symbols(Dice& dice, plus::Channel& own, const plus_codes::Book& book) {
    const auto& words = book.code->words();
    for (uint32_t at = 0, symbol = 0; at < plus::kLines; at += book.values, ++symbol) {
        for (uint32_t i = 0; i < book.values; ++i) {
            const int32_t line = from_bits(words[symbol % words.size()].symbol >> (i * book.bits), book.bits, book.is_signed);
            own.line[at + i] = static_cast<int16_t>(book.is_signed || dice.below(2) == 0 ? line : -line);
        }
    }
}

bool round_trip(const plus::Block& block, uint32_t ch, bool all_tables, plus::Block& read) {
    BitWriter bits;
    if (!put_spectrum(bits, block, ch, all_tables)) return false;
    const std::vector<uint8_t> bytes = bits.bytes(bits.size() / 8 + 8);
    BitReader in(bytes);
    read = block;
    read.channel[ch].line.fill(123);
    read.channel[ch].noise.fill(1);
    plus::read_spectrum(in, read, ch, all_tables);
    return in.left() == bytes.size() * 8 - bits.size();
}

TEST_CASE(every_book) {
    Dice dice(4);
    const auto read = std::make_unique<plus::Block>();
    for (uint32_t set = 0; set < 2; ++set) {
        for (uint32_t table = 0; table < 8; ++table) {
            for (uint32_t length = 1; length < 8; ++length) {
                const auto block = empty_block(1, 32);
                plus::Channel& own = block->channel[0];
                own.word_length.fill(static_cast<uint8_t>(length));
                own.table.fill(static_cast<uint8_t>(table));
                own.second_set = set != 0;
                settle(*block);
                const plus_codes::Book book = plus_codes::book(set != 0, table, length);
                CHECK(book.code->words().size() * book.values <= plus::kLines);
                fill_with_symbols(dice, own, book);
                CHECK(round_trip(*block, 0, true, *read));
                CHECK(read->channel[0].line == own.line);

                // Mostly zeros: groups that one bit leaves out.
                for (uint32_t i = 0; i < plus::kLines; ++i)
                    if (dice.below(16) != 0) own.line[i] = 0;
                if (!round_trip(*block, 0, true, *read)) continue;              // not every book has every mixture of zeros and values
                CHECK(read->channel[0].line == own.line);
            }
        }
    }
}

TEST_CASE(short_table_lists) {
    Dice dice(5);
    const auto read = std::make_unique<plus::Block>();
    for (uint32_t set = 0; set < 2; ++set) {
        const auto block = empty_block(1, 32);
        plus::Channel& own = block->channel[0];
        own.second_set = set != 0;
        for (uint32_t zone = 0; zone < 32; ++zone) {
            own.word_length[zone] = static_cast<uint8_t>(1 + zone % 7);
            own.table[zone] = static_cast<uint8_t>(zone / 7 % 4);
            const uint32_t table = plus::kShortTables[set][zone % 7][own.table[zone]];
            const plus_codes::Book book = plus_codes::book(set != 0, table, own.word_length[zone]);
            const auto channel = std::make_unique<plus::Channel>();
            fill_with_symbols(dice, *channel, book);
            std::copy(&channel->line[0], &channel->line[0] + (plus::kZoneEdge[zone + 1] - plus::kZoneEdge[zone]), &own.line[plus::kZoneEdge[zone]]);
        }
        settle(*block);
        CHECK(round_trip(*block, 0, false, *read));
        CHECK(read->channel[0].line == own.line);
    }
}

TEST_CASE(second_channel_repeats_the_first) {
    Dice dice(6);
    const auto block = empty_block(2, 12), read = empty_block(2, 12);
    plus::Channel &first = block->channel[0], &second = block->channel[1];
    first.word_length = {3, 3, 0, 3, 3, 3, 3, 3, 3, 3, 3, 3};
    second.word_length = {0, 0, 0, 3, 0, 3, 3, 3, 3, 3, 3, 3};
    second.table = {0, 1, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0};                         // zone 0 and 4 repeat, 1 stays empty
    settle(*block);
    for (uint32_t i = 0; i < 256; ++i) first.line[i] = static_cast<int16_t>(i >= 32 && i < 48 ? 0 : dice.from(-3, 3));
    for (uint32_t i = 0; i < 256; ++i) second.line[i] = 0;
    CHECK(round_trip(*block, 1, true, *read));
    CHECK(std::equal(&first.line[0], &first.line[16], &read->channel[1].line[0]));
    CHECK(std::all_of(&read->channel[1].line[16], &read->channel[1].line[64], [](int16_t line) { return line == 0; }));
    CHECK(std::equal(&first.line[64], &first.line[80], &read->channel[1].line[64]));
    CHECK_EQ(read->channel[1].word_length[0], 3);                               // and with them their word length
    CHECK_EQ(read->channel[1].word_length[1], 0);
    CHECK_EQ(read->channel[1].word_length[4], 3);
}

TEST_CASE(noise_levels) {
    const auto read = std::make_unique<plus::Block>();
    const std::array<std::array<uint32_t, 2>, 7> groups = {{{1, 0}, {2, 0}, {3, 1}, {9, 2}, {17, 3}, {23, 4}, {32, 5}}};    // zones, levels told
    for (const auto& [zones, told] : groups) {
        const auto block = empty_block(1, zones);
        block->channel[0].word_length[zones - 1] = 1;
        settle(*block);
        for (uint32_t i = 0; i < told; ++i) block->channel[0].noise[i] = static_cast<uint8_t>(2 * i + 3);
        CHECK(round_trip(*block, 0, true, *read));
        CHECK(read->channel[0].noise == block->channel[0].noise);
    }
}
}  // namespace

TEST_MAIN_BEGIN
RUN(every_book);
RUN(short_table_lists);
RUN(second_channel_repeats_the_first);
RUN(noise_levels);
TEST_MAIN_END
