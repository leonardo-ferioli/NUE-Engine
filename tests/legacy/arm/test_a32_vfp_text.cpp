// What the emitter writes for VFPv2 (a32/emit/vfp.cpp, VFP.md). What the text does is the business of the guest in a32/vfp.
#include "a32/decode/tables.hpp"
#include "a32/emit/writer.hpp"
#include "nue_test.h"

#include <initializer_list>

using namespace nue::legacy::arm;
using namespace nue::legacy::arm::tool;
using a32::Instr;
using a32::Op;

namespace {

struct Word { uint32_t word; const char* text; };
constexpr Word kWords[] = {
#include "a32/vfp/words.inc"
};
constexpr uint32_t kPlace = 0x1000;

void segment(Unit& unit, std::initializer_list<uint32_t> words, bool write = false) {
    Segment s;
    s.name = "text";
    s.address = kPlace;
    s.execute = true;
    s.write = write;
    for (const uint32_t w : words) for (int k = 0; k < 4; ++k) s.bytes.push_back(uint8_t(w >> (8 * k)));
    s.size = s.bytes.size();
    unit.program.name = "p";
    unit.program.isa = Isa::V6K;
    unit.program.segments.push_back(std::move(s));
}

// The statements of one instruction, one after the other.
struct Emitted {
    Unit unit;
    std::string text;
    bool taken = false;
    explicit Emitted(const Instr& i, uint32_t live = a32::kNZCV, std::initializer_list<uint32_t> words = {}, bool write = false) {
        segment(unit, words, write);
        const a32::Image image(unit.program);
        const a32::Analysis analysis{};
        const a32::CodeFunction function{};
        a32::Writer w{unit, image, analysis, function, {}, live};
        taken = a32::emit_vfp(w, i);
        bool space = false;
        for (const char c : w.text) {
            if (c == ' ' || c == '\n') { space = !text.empty(); continue; }
            if (space) text += ' ';
            space = false;
            text += c;
        }
    }
};
// decode_vfp() itself, because the table of rows gives two of these words to a later processor (test_a32_vfp_decode.cpp).
Instr decoded(uint32_t word, uint32_t pc = kPlace) {
    Instr i;
    i.pc = pc;
    i.raw = word;
    i.cond = uint8_t(word >> 28);
    const Row* const row = a32::vfp_table().find(word, Since::V7);
    CHECK(row && a32::decode_vfp(i, a32::VfpRow(row->op), word));
    return i;
}
std::string emitted(uint32_t word) { return Emitted(decoded(word)).text; }
bool same(const std::string& got, const char* wanted) {
    if (got == wanted) return true;
    std::printf("  \"%s\"\n  and not\n  \"%s\"\n", got.c_str(), wanted);
    return false;
}

}  // namespace

TEST_CASE(arithmetic) {
    CHECK(same(emitted(0xEE300A81), "c.s[0] = a32_vadd(c.s[1], c.s[2], c.fpscr);"));
    CHECK(same(emitted(0xEE310B42), "c.d[0] = a32_vsub(c.d[1], c.d[2], c.fpscr);"));
    CHECK(same(emitted(0xEE000A81), "c.s[0] = a32_vmla(c.s[0], c.s[1], c.s[2], c.fpscr);"));
    CHECK(same(emitted(0xEE100AC1), "c.s[0] = a32_vnmla(c.s[0], c.s[1], c.s[2], c.fpscr);"));
    CHECK(same(emitted(0xEEB10AC1), "c.s[0] = a32_vsqrt(c.s[2], c.fpscr);"));
    // bits, and no arithmetic
    CHECK(same(emitted(0xEEB00A41), "c.sw[0] = c.sw[2];"));
    CHECK(same(emitted(0xEEB00AC1), "c.sw[0] = c.sw[2] & 0x7FFFFFFFu;"));
    CHECK(same(emitted(0xEEB10B42), "c.dw[0] = c.dw[2] ^ 0x8000000000000000ull;"));
}
// Outside the first bank the running guest decides: from s8 on, and from d4 on.
TEST_CASE(short_vectors) {
    CHECK(same(emitted(0xEE384A05), "if (A32_VFP_LEN) a32_vfp_vector<A32Vfp::Add>(c.s, 8, 16, 10, c.fpscr); else c.s[8] = a32_vadd(c.s[16], c.s[10], c.fpscr);"));
    CHECK(same(emitted(0xEE783A05), "c.s[7] = a32_vadd(c.s[16], c.s[10], c.fpscr);"));
    CHECK(same(emitted(0xEE084B03), "if (A32_VFP_LEN) a32_vfp_vector<A32Vfp::Mla>(c.d, 4, 8, 3, c.fpscr); else c.d[4] = a32_vmla(c.d[4], c.d[8], c.d[3], c.fpscr);"));
    CHECK(same(emitted(0xEE083B03), "c.d[3] = a32_vmla(c.d[3], c.d[8], c.d[3], c.fpscr);"));
    CHECK(same(emitted(0xEEB08A62), "if (A32_VFP_LEN) a32_vfp_vector<A32Vfp::Mov>(c.s, 16, 16, 5, c.fpscr); else c.sw[16] = c.sw[5];"));
    // never one, whatever LEN says
    CHECK(same(emitted(0xEEB4AA64), "a32_vcmp(c.s[20], c.s[9], c.fpscr);"));
    CHECK(same(emitted(0xEEF89ACE), "c.s[19] = a32_vcvt_from_s32<float>(c.sw[28], c.fpscr);"));
    CHECK(same(emitted(0xEE092A90), "c.sw[19] = c.r[2];"));
}
TEST_CASE(conversions) {
    CHECK(same(emitted(0xEEF50AC0), "a32_vcmpe(c.s[1], 0.0f, c.fpscr);"));
    CHECK(same(emitted(0xEEB51B40), "a32_vcmp(c.d[1], 0.0, c.fpscr);"));
    CHECK(same(emitted(0xEEB7CAE4), "c.d[12] = a32_vcvt_f64(c.s[9], c.fpscr);"));
    CHECK(same(emitted(0xEEF7ABCC), "c.s[21] = a32_vcvt_f32(c.d[12], c.fpscr);"));
    CHECK(same(emitted(0xEEB89B4B), "c.d[9] = a32_vcvt_from_u32<double>(c.sw[22], c.fpscr);"));
    CHECK(same(emitted(0xEEFD9A4E), "c.sw[19] = a32_vcvtr_s32(c.s[28], c.fpscr);"));
    CHECK(same(emitted(0xEEBC0BC2), "c.sw[0] = a32_vcvt_u32(c.d[2], c.fpscr);"));
}
TEST_CASE(between_the_registers) {
    CHECK(same(emitted(0xEE192A90), "c.r[2] = c.sw[19];"));
    CHECK(same(emitted(0xEE192B10), "c.r[2] = c.sw[18];"));
    CHECK(same(emitted(0xEE392B10), "c.r[2] = c.sw[19];"));                     // vmov.32 r2, d9[1]
    CHECK(same(emitted(0xEE292B10), "c.sw[19] = c.r[2];"));
    CHECK(same(emitted(0xEC510B12), "c.r[0] = c.sw[4]; c.r[1] = c.sw[5];"));
    CHECK(same(emitted(0xEC43CB1F), "c.dw[15] = uint64_t(c.r[3]) << 32 | c.r[12];"));
    CHECK(same(emitted(0xEC432A3E), "c.sw[29] = c.r[2]; c.sw[30] = c.r[3];"));
    CHECK(same(emitted(0xEEE12A10), "A32_VMSR(c.r[2]);"));
    CHECK(same(emitted(0xEEF13A10), "c.r[3] = c.fpscr;"));
    CHECK(same(emitted(0xEEF1FA10), "c.n = c.fpscr >> 31; c.z = c.fpscr >> 30 & 1; c.c = c.fpscr >> 29 & 1; c.v = c.fpscr >> 28 & 1;"));
    const Emitted some(decoded(0xEEF1FA10), a32::kZ), none(decoded(0xEEF1FA10), 0);
    CHECK(same(some.text, "c.z = c.fpscr >> 30 & 1;"));                         // as far as somebody reads them
    CHECK(none.taken && none.text.empty());
}
TEST_CASE(memory) {
    CHECK(same(emitted(0xED901A02), "c.sw[2] = A32_LD32(c.r[0] + 0x8u);"));
    CHECK(same(emitted(0xED1D2B04), "const uint32_t a = c.r[13] - 0x10u; c.dw[2] = uint64_t(A32_LD32(a + 4)) << 32 | A32_LD32(a);"));
    CHECK(same(emitted(0xED801A00), "A32_ST32(c.r[0], c.sw[2]);"));
    CHECK(same(emitted(0xED802B02), "const uint32_t a = c.r[0] + 0x8u; A32_ST32(a, c.sw[4]); A32_ST32(a + 4, c.sw[5]);"));
    CHECK(same(emitted(0xECB00A02), "const uint32_t a = c.r[0]; c.sw[0] = A32_LD32(a); c.sw[1] = A32_LD32(a + 4); c.r[0] = a + 8;"));
    CHECK(same(emitted(0xED2D8B02), "const uint32_t a = c.r[13] - 8; A32_ST32(a, c.sw[16]); A32_ST32(a + 4, c.sw[17]); c.r[13] = a;"));
    CHECK(same(emitted(0xEC900B05), "const uint32_t a = c.r[0]; c.dw[0] = uint64_t(A32_LD32(a + 4)) << 32 | A32_LD32(a); c.dw[1] = uint64_t(A32_LD32(a + 12)) << 32 | A32_LD32(a + 8);"));
    CHECK(same(emitted(0xECB00B03), "const uint32_t a = c.r[0]; c.dw[0] = uint64_t(A32_LD32(a + 4)) << 32 | A32_LD32(a); c.r[0] = a + 12;"));     // fldmiax: a word more
}
TEST_CASE(literals) {                                                           // what nobody can write is a number of the text
    const Instr single = decoded(0xED9F0A00), wide = decoded(0xED9F0B00);       // [pc]: two words after the instruction
    CHECK(same(Emitted(single, 15, {0, 0, 0x3F800000, 0x40000000}).text, "c.sw[0] = 0x3F800000u;"));
    CHECK(same(Emitted(wide, 15, {0, 0, 0x3F800000, 0x40000000}).text, "c.dw[0] = uint64_t(0x40000000u) << 32 | 0x3F800000u;"));
    CHECK(same(Emitted(single, 15, {0, 0, 0x3F800000}, true).text, "c.sw[0] = A32_LD32(0x1008u);"));
    CHECK(same(Emitted(wide, 15, {0, 0, 0x3F800000}).text, "const uint32_t a = 0x1008u; c.dw[0] = uint64_t(A32_LD32(a + 4)) << 32 | A32_LD32(a);"));       // half of it is there
}
// Every word of the list becomes something, without a complaint.
TEST_CASE(every_word) {
    for (const Word& w : kWords) {
        const Emitted e(decoded(w.word));
        const bool good = e.taken && !e.text.empty() && e.unit.problems.empty() && e.text.find("UNIMPLEMENTED") == std::string::npos;
        if (!good) std::printf("  %08X %s\n", w.word, w.text);
        CHECK(good);
    }
}
// Through the whole front end: braces around what has several lines, the condition, and a comparison whose flags are read once.
TEST_CASE(inside_a_function) {
    Unit unit;
    segment(unit, {0xEE300A81, 0x1E384A05, 0xEEB40A60, 0xEEF1FA10, 0xD3A00001, 0xE12FFF1E});                       // vadd, vaddne, vcmp, vmrs, movle, bx lr
    unit.program.functions.push_back({kPlace, 0, "f", false});
    unit.options.comments = false;
    a32::translate(unit);
    CHECK_EQ(unit.problems.size(), 0u);
    const std::string& text = unit.code.at(kPlace);
    CHECK(text.find("\n    c.s[0] = a32_vadd(c.s[1], c.s[2], c.fpscr);\n") != std::string::npos);
    CHECK(text.find("    if (!c.z) {\n        if (A32_VFP_LEN) a32_vfp_vector<A32Vfp::Add>(c.s, 8, 16, 10, c.fpscr);\n        else c.s[8] = a32_vadd(c.s[16], c.s[10], c.fpscr);\n    }\n") != std::string::npos);
    CHECK(text.find("\n    a32_vcmp(c.s[0], c.s[1], c.fpscr);\n") != std::string::npos);
    CHECK(text.find("c.z = c.fpscr >> 30 & 1;") != std::string::npos);
    CHECK(text.find("    if (c.z || c.n != c.v) {\n") != std::string::npos);
}

TEST_MAIN_BEGIN
RUN(arithmetic);
RUN(short_vectors);
RUN(conversions);
RUN(between_the_registers);
RUN(memory);
RUN(literals);
RUN(every_word);
RUN(inside_a_function);
TEST_MAIN_END
