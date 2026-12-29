// The prefix codes of both codecs: every symbol of every code goes through, codewords end where they should, and no sequence of bits is without a meaning.
#include "nue_test.h"
#include "atrac3plus/tables.hpp"
#include "common/bit_reader.hpp"
#include "plus_codes.hpp"
#include "three_writer.hpp"
#include <algorithm>
#include <array>
#include <cstdlib>

using namespace nue::legacy::atrac;
using namespace atrac_test;

namespace {
void check(const PrefixCode& code, const CodeWriter& writer) {
    CHECK(code.complete());
    CHECK_EQ(code.size(), writer.words().size());
    bool right = true;
    for (const CodeWriter::Word& word : writer.words()) {
        for (uint32_t before = 0; before < 9; before += 4) {                    // at other places of a byte, and with other bits behind it
            BitWriter bits;
            bits.put(1, before);
            bits.put(word.bits, word.length);
            bits.put(before == 4 ? 0xFFFF : 0, 16);
            const auto bytes = bits.bytes();
            BitReader in(bytes);
            in.skip(before);
            right &= code.read(in) == word.symbol && in.left() == bytes.size() * 8 - before - word.length;
        }
    }
    CHECK(right);
}
template <typename Codes>
void check_all(const Codes& codes, const std::vector<CodeWriter>& writers) {
    CHECK_EQ(codes.size(), writers.size());
    for (size_t i = 0; i < writers.size(); ++i) check(codes[i], writers[i]);
}

TEST_CASE(bits_in_order) {
    const std::array<uint8_t, 4> bytes = {0xA5, 0x0F, 0xFF, 0x01};
    BitReader in(bytes);
    CHECK_EQ(in.take(4), 0xAu);
    CHECK_EQ(in.peek(12), 0x50Fu);
    CHECK_EQ(in.take(24), 0x50FFF0u);
    CHECK(!in.flag());
    CHECK_EQ(in.left(), size_t{3});
    CHECK_EQ(in.take(3), 1u);
    CHECK_EQ(in.left(), size_t{0});
    CHECK(!in.overrun());
    CHECK_EQ(in.take(24), 0u);                          // nothing there: zeros, and it is known
    CHECK(in.overrun());
    CHECK_EQ(signed_bits(0xF, 4), -1);
    CHECK_EQ(signed_bits(0x38, 4), -8);
    CHECK_EQ(signed_bits(0x7, 4), 7);
}
TEST_CASE(codes_of_atrac3plus) {
    const plus::Codes& all = plus::codes();
    check_all(all.word_length, plus_codes::word_length());
    check_all(all.code_table, plus_codes::code_table());
    check_all(all.scale_factor, plus_codes::scale_factor());
    check_all(all.gain, plus_codes::gain());
    check_all(all.tone, plus_codes::tone());
    check_all(all.spectrum, plus_codes::spectrum());
}
TEST_CASE(books_of_atrac3plus) {
    bool right = true;
    for (uint32_t set = 0; set < 2; ++set)
        for (uint32_t table = 0; table < 8; ++table)
            for (uint32_t length = 1; length < 8; ++length) {
                const plus::Book book = plus::book(set != 0, table, length);
                const plus_codes::Book writer = plus_codes::book(set != 0, table, length);
                right &= book.group == writer.group && book.values == writer.values && book.bits == writer.bits && book.is_signed == writer.is_signed;
                right &= book.code->size() == writer.code->words().size() && 16 % (book.group * book.values) == 0;     // groups end where the smallest zone does
                // The largest line of each word length, with either sign, is what the codebooks reach.
                constexpr int32_t most[8] = {0, 1, 2, 3, 5, 7, 15, 31};
                int32_t reached = 0;
                for (const CodeWriter::Word& word : writer.code->words())
                    for (uint32_t i = 0; i < book.values; ++i) {
                        const uint32_t value = (word.symbol >> (i * book.bits)) & ((1u << book.bits) - 1);
                        reached = std::max(reached, book.is_signed ? std::abs(signed_bits(value, book.bits)) : static_cast<int32_t>(value));
                    }
                right &= reached == most[length];
            }
    CHECK(right);
}
TEST_CASE(codes_of_atrac3) {
    // The decoder keeps them to itself: they are read as mantissas.
    for (uint32_t selector = 1; selector < 8; ++selector) {
        const CodeWriter& writer = three_codes()[selector - 1];
        bool right = true;
        for (const CodeWriter::Word& word : writer.words()) {
            BitWriter bits;
            bits.put(word.bits, word.length);
            const auto bytes = bits.bytes(4);
            BitReader in(bytes);
            std::array<int32_t, 2> read{};
            three::read_mantissas(in, selector, false, read.data(), selector == 1 ? 2 : 1);
            right &= in.left() == bytes.size() * 8 - word.length;
            if (selector != 1) right &= read[0] == static_cast<int32_t>(word.symbol) - 31;
            else right &= three_pair_symbol(read[0], read[1]) == word.symbol;
        }
        CHECK(right);
    }
}
}  // namespace

TEST_MAIN_BEGIN
RUN(bits_in_order);
RUN(codes_of_atrac3plus);
RUN(books_of_atrac3plus);
RUN(codes_of_atrac3);
TEST_MAIN_END
