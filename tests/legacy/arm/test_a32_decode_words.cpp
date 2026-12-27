// ARM state, held against a second decoder that shares nothing with NUE's (a32/decode/reference.py): some two thousand words with their texts, among them some for every row
// of the table, and all 4,096 combinations of the bits that divide the table with 32 fillings of the others, as checksums.
#include "a32/decode/compare.hpp"
#include "a32/decode/tables.hpp"
#include "nue_test.h"

#include <set>
#include <vector>

using namespace decode_test;

namespace {

struct Word { uint32_t word; const char* v4t; const char* v5te; };           // v5te: null when it is the same
constexpr Word kWords[] = {
#include "a32/decode/arm_words.inc"
};
struct Part { uint32_t high, v4t, v5te; };
constexpr Part kSpace[] = {
#include "a32/decode/arm_space.inc"
};
constexpr uint32_t kWordsAt = 0x08000100, kSpaceAt = 0x03000000;
constexpr uint32_t kConditions[] = {14, 0, 11, 15};
constexpr uint32_t kFillings[] = {0x00000001, 0x00012302, 0x000FF00E, 0x000FFF0F, 0x000F0003, 0x00054700, 0x000D800C, 0x000EEE0E};

std::vector<uint32_t> part(uint32_t high) {
    std::vector<uint32_t> words;
    for (uint32_t low = 0; low < 16; ++low)
        for (const uint32_t c : kConditions)
            for (const uint32_t rest : kFillings) words.push_back(c << 28 | high << 20 | rest | low << 4);
    return words;
}
std::string lines_of(uint32_t high, Isa isa) {
    std::string lines;
    for (const uint32_t w : part(high)) {
        char number[16];
        std::snprintf(number, sizeof number, "%08X ", w);
        lines += number + arm_text(kSpaceAt, w, isa) + "\n";
    }
    return lines;
}

}  // namespace

TEST_CASE(words_and_their_texts) {
    for (const Word& w : kWords) {
        const std::string v4 = arm_text(kWordsAt, w.word, Isa::V4T), v5 = arm_text(kWordsAt, w.word, Isa::V5TE);
        const char* const wanted = w.v5te ? w.v5te : w.v4t;
        if (v4 != w.v4t || v5 != wanted) std::printf("  %08X\n", w.word);
        CHECK(same(v4, w.v4t));
        CHECK(same(v5, wanted));
    }
}
TEST_CASE(the_whole_space) {
    CHECK_EQ(std::size(kSpace), 256u);
    for (const Part& p : kSpace)
        for (const Isa isa : {Isa::V4T, Isa::V5TE}) {
            const std::string lines = lines_of(p.high, isa);
            const bool same = checksum(lines) == (isa == Isa::V4T ? p.v4t : p.v5te);
            CHECK(same);
            if (!same) { std::printf("  bits 27 to 20 = %02X\n", p.high); show(isa == Isa::V4T ? "ARMv4T" : "ARMv5TE", lines); }
        }
}
// The words above meet every row that the two processors have: with an instruction that is one, except for the row that says that there is none.
TEST_CASE(every_row) {
    std::set<const Row*> met, read;
    for (const Word& w : kWords)
        if (const Row* const row = a32::arm_table().find(w.word, Since::V5)) {
            met.insert(row);
            if (arm_text(kWordsAt, w.word, Isa::V5TE) != "-") read.insert(row);
        }
    for (const Row& row : a32::arm_table().rows()) {
        if (row.since > Since::V5) continue;
        const bool none = a32::ArmRow(row.op) == a32::ArmRow::UDF;
        if (!met.count(&row) || !(read.count(&row) || none)) std::printf("  no word for %s %s\n", row.name, row.pattern);
        CHECK(met.count(&row));
        CHECK(none ? !read.count(&row) : read.count(&row) == 1);
    }
}
// A processor refuses the rows of the next one, and keeps the meaning of all that the last one had. The one exception: msr without a field, which does nothing, is where the
// ARMv6K has its hints.
TEST_CASE(each_adds_to_the_last) {
    uint32_t changed = 0, unexplained = 0, later = 0;
    const auto look = [&](uint32_t w) {
        const std::string v4 = arm_text(kWordsAt, w, Isa::V4T), v5 = arm_text(kWordsAt, w, Isa::V5TE), v6 = arm_text(kWordsAt, w, Isa::V6K);
        const bool hint = (w & 0x0FFFF000) == 0x0320F000, vfp = (w >> 25 & 7) >= 6 && (w >> 9 & 7) == 5;
        if ((v4 != "-" && v4 != v5) || (v5 != "-" && v5 != v6 && !hint)) { ++changed; std::printf("  %08X %s | %s | %s\n", w, v4.c_str(), v5.c_str(), v6.c_str()); }
        const Row* const five = a32::arm_table().find(w, Since::V5);
        const Row* const six = a32::arm_table().find(w, Since::V6);
        if ((v4 == "-" && v5 != "-" && !(five && (five->since == Since::V5 || v5.find(" p1") != std::string::npos))) || (v5 == "-" && v6 != "-" && !vfp && !(six && six->since == Since::V6))) {
            ++unexplained;
            std::printf("  %08X %s | %s | %s\n", w, v4.c_str(), v5.c_str(), v6.c_str());
        }
        const Row* const newest = a32::arm_table().find(w, Since::V8);
        if (!six && newest && v6 != "-" && !vfp) ++later;                   // movw, bfi, sdiv, ldrht: of nobody here
    };
    for (const Word& w : kWords) look(w.word);
    for (uint32_t high = 0; high < 256; ++high) for (const uint32_t w : part(high)) look(w);
    CHECK_EQ(changed, 0u);
    CHECK_EQ(unexplained, 0u);
    CHECK_EQ(later, 0u);
}

TEST_MAIN_BEGIN
RUN(words_and_their_texts);
RUN(the_whole_space);
RUN(every_row);
RUN(each_adds_to_the_last);
TEST_MAIN_END
