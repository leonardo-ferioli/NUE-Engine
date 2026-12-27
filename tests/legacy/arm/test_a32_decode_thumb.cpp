// Every halfword of Thumb, and every first half of a bl with each kind of second half, held against a second decoder that shares nothing with NUE's (a32/decode/reference.py).
#include "a32/decode/compare.hpp"
#include "a32/decode/tables.hpp"
#include "nue_test.h"

using namespace decode_test;
using a32::Instr;
using a32::Op;

namespace {

struct Halfwords { uint32_t first, v4t, v5te; const char* text; };
constexpr Halfwords kBlocks[] = {
#include "a32/decode/thumb.inc"
};
constexpr uint32_t kSeconds[] = {0x0000, 0xF000, 0xF800, 0xFFFF, 0xE800, 0xEFFE, 0xE801};
constexpr uint32_t kImage = 0x02000000;                 // each halfword at its place in an image that holds them all: literals are met at both alignments

std::string block(uint32_t first, Isa isa) {
    std::string lines;
    for (uint32_t h = first; h < first + 64; ++h) {
        const size_t seconds = h >> 11 == 30 ? std::size(kSeconds) : 1;
        for (size_t n = 0; n < seconds; ++n) {
            char number[16];
            std::snprintf(number, sizeof number, "%04X ", h);
            lines += number + thumb_text(kImage + 2 * h, h, kSeconds[n], isa) + "\n";
        }
    }
    return lines;
}

}  // namespace

TEST_CASE(every_halfword) {
    CHECK_EQ(std::size(kBlocks), 1024u);
    for (const Halfwords& b : kBlocks) {
        CHECK(same(thumb_text(kImage + 2 * b.first, b.first, 0, Isa::V5TE), b.text));
        for (const Isa isa : {Isa::V4T, Isa::V5TE}) {
            const std::string lines = block(b.first, isa);
            const bool same = checksum(lines) == (isa == Isa::V4T ? b.v4t : b.v5te);
            CHECK(same);
            if (!same) show(isa == Isa::V4T ? "ARMv4T" : "ARMv5TE", lines);
        }
    }
}
// Each processor has what the one before it had, with the same meaning, and what it has more comes from a row of its own.
TEST_CASE(each_adds_to_the_last) {
    uint32_t changed = 0, unexplained = 0, left_over = 0;
    for (uint32_t h = 0; h < 0x10000; ++h) {
        for (const uint32_t second : {0x0000u, 0xF802u, 0xE802u}) {
            const uint32_t pc = kImage + 2 * h;
            const std::string v4 = thumb_text(pc, h, second, Isa::V4T), v5 = thumb_text(pc, h, second, Isa::V5TE), v6 = thumb_text(pc, h, second, Isa::V6K);
            const bool blx = h >> 11 == 30 && second == 0xE802;
            if ((v4 != "-" && v4 != v5 && !blx) || (v5 != "-" && v5 != v6)) ++changed;
            const auto since = [&](Since s) { const Row* const row = a32::thumb_table().find(h, s); return row && row->since == s; };
            if ((v4 == "-" && v5 != "-" && !since(Since::V5)) || (v5 == "-" && v6 != "-" && !since(Since::V6))) ++unexplained;
            const Instr i = a32::decode_thumb(pc, uint16_t(h), uint16_t(second), Isa::V4T);
            if (i.op == Op::Undefined && (i.rd >= 0 || i.rn >= 0 || i.has_imm || i.list || i.size != 2 || i.raw != h)) ++left_over;     // nothing half filled is left
        }
    }
    CHECK_EQ(changed, 0u);
    CHECK_EQ(unexplained, 0u);
    CHECK_EQ(left_over, 0u);
}

TEST_MAIN_BEGIN
RUN(every_halfword);
RUN(each_adds_to_the_last);
TEST_MAIN_END
