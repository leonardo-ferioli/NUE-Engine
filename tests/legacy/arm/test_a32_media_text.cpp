// What the emitter writes for the ARMv6 (a32/emit/media.cpp, MEDIA.md), and what it refuses. What the text does is the business of the guest in a32/media.
#include "a32/emit/writer.hpp"
#include "nue_test.h"

using namespace nue::legacy::arm;
using namespace nue::legacy::arm::tool;
using a32::Instr;
using a32::Op;

namespace {

struct Word { uint32_t word; const char* text; };
constexpr Word kWords[] = {
#include "a32/media/words.inc"
};
constexpr uint32_t kPlace = 0x1000;

// The statements of one instruction, one after the other.
struct Emitted {
    Unit unit;
    std::string text;
    bool taken = false;
    explicit Emitted(const Instr& i, Landings landings = Landings::Auto) {
        unit.program.name = "p";
        unit.program.isa = Isa::V6K;
        unit.options.landings = landings;
        const a32::Image image(unit.program);
        const a32::Analysis analysis{};
        const a32::CodeFunction function{};
        a32::Writer w{unit, image, analysis, function, {}};
        taken = a32::emit_media(w, i);
        bool space = false;
        for (const char c : w.text) {
            if (c == ' ' || c == '\n') { space = !text.empty(); continue; }
            if (space) text += ' ';
            space = false;
            text += c;
        }
    }
};
std::string emitted(uint32_t word) { return Emitted(a32::decode_arm(kPlace, word, Isa::V6K)).text; }
bool same(const std::string& got, const char* wanted) {
    if (got == wanted) return true;
    std::printf("  \"%s\"\n  and not\n  \"%s\"\n", got.c_str(), wanted);
    return false;
}
void program_of(Unit& unit, std::initializer_list<uint32_t> words) {
    Segment s;
    s.name = "text";
    s.address = kPlace;
    s.execute = true;
    for (const uint32_t w : words) for (int k = 0; k < 4; ++k) s.bytes.push_back(uint8_t(w >> (8 * k)));
    s.size = s.bytes.size();
    unit.program.name = "p";
    unit.program.isa = Isa::V6K;
    unit.program.segments.push_back(std::move(s));
}
bool mentions(const std::vector<std::string>& lines, const char* what) { for (const std::string& l : lines) if (l.find(what) != std::string::npos) return true; return false; }

}  // namespace

TEST_CASE(statements) {
    CHECK(same(emitted(0xE6510F92), "c.r[0] = a32_uadd8(c.r[1], c.r[2], c.ge);"));
    CHECK(same(emitted(0xE6310F52), "c.r[0] = a32_shsax(c.r[1], c.r[2]);"));
    CHECK(same(emitted(0xE6810FB2), "c.r[0] = a32_sel(c.r[1], c.r[2], c.ge);"));
    CHECK(same(emitted(0xE6EF0072), "c.r[0] = a32_uxtb(c.r[2]);"));
    CHECK(same(emitted(0xE6A10872), "c.r[0] = c.r[1] + a32_sxtb(a32_ror(c.r[2], 16));"));
    CHECK(same(emitted(0xE6C10472), "c.r[0] = a32_add_halves(c.r[1], a32_uxtb16(a32_ror(c.r[2], 8)));"));
    CHECK(same(emitted(0xE6810812), "c.r[0] = a32_pkhbt(c.r[1], c.r[2] << 16);"));
    CHECK(same(emitted(0xE6810052), "c.r[0] = a32_pkhtb(c.r[1], uint32_t(int32_t(c.r[2]) >> 31));"));
    CHECK(same(emitted(0xE6A70051), "c.r[0] = a32_ssat(uint32_t(int32_t(c.r[1]) >> 31), 8, c.q);"));
    CHECK(same(emitted(0xE6E80F31), "c.r[0] = a32_usat16(c.r[1], 8, c.q);"));
    CHECK(same(emitted(0xE7803211), "c.r[0] = c.r[3] + a32_usad8(c.r[1], c.r[2]);"));
    CHECK(same(emitted(0xE700F231), "c.r[0] = a32_smuad(c.r[1], a32_ror(c.r[2], 16), c.q);"));
    CHECK(same(emitted(0xE700F251), "c.r[0] = a32_smusd(c.r[1], c.r[2]);"));
    CHECK(same(emitted(0xE7003251), "c.r[0] = a32_smlsd(c.r[1], c.r[2], c.r[3], c.q);"));
    CHECK(same(emitted(0xE750F231), "c.r[0] = a32_smmul(c.r[1], c.r[2], 0x80000000u);"));
    CHECK(same(emitted(0xE75032D1), "c.r[0] = a32_smmls(c.r[1], c.r[2], c.r[3], 0u);"));
    CHECK(same(emitted(0xE7410312), "const uint64_t v = a32_smlald(c.r[2], c.r[3], uint64_t(c.r[1]) << 32 | c.r[0]); c.r[0] = uint32_t(v); c.r[1] = uint32_t(v >> 32);"));
    CHECK(same(emitted(0xE1910F9F), "A32_ALIGNED(c.r[1], 4, 0x1000u); c.r[0] = A32_LDREX(c.r[1]);"));
    CHECK(same(emitted(0xE1C10F92), "c.r[0] = A32_STREXB(c.r[1], c.r[2]);"));
    CHECK(same(emitted(0xE1A10F92), "A32_ALIGNED(c.r[1], 8, 0x1000u); c.r[0] = A32_STREXD(c.r[1], uint64_t(c.r[3]) << 32 | c.r[2]);"));
    CHECK(same(emitted(0xF57FF01F), "A32_CLREX();"));
    CHECK(same(emitted(0xF10E0093), "A32_CPS(0x9Fu, 0x93u); A32_POLL(0, 0x1004u);"));
    CHECK(same(emitted(0xF1080100), ""));                                       // cpsie a: aborts that come late, of which there are none
    CHECK(same(emitted(0xF96D0513), "A32_SRS(0x13u, -8, -8);"));
    CHECK(same(emitted(0xF8310A00), "const uint32_t a = c.r[1] - 4u; c.r[1] = c.r[1] - 8u; A32_RFE(a);"));
    CHECK(same(emitted(0xE320F002), "A32_WAIT();"));
    CHECK(same(emitted(0xE320F004), ""));
}
// Every word of the list becomes something, without a complaint.
TEST_CASE(every_word) {
    for (const Word& w : kWords) {
        const Emitted e(a32::decode_arm(kPlace, w.word, Isa::V6K));
        const bool good = e.taken && e.unit.problems.empty() && e.text.find("UNIMPLEMENTED") == std::string::npos;
        if (!good) std::printf("  %08X %s\n", w.word, w.text);
        CHECK(good);
    }
}
// A poll is a place that the guest can leave from. With landings = "all" each of them is a row of the table, and the one behind cps would be none.
TEST_CASE(polls_after_cps) {
    const Instr i = a32::decode_arm(kPlace, 0xF10C0080, Isa::V6K);              // cpsid i
    CHECK(same(Emitted(i, Landings::Auto).text, "A32_CPS(0x80u, 0x80u); A32_POLL(0, 0x1004u);"));
    CHECK(same(Emitted(i, Landings::All).text, "A32_CPS(0x80u, 0x80u);"));
}
TEST_CASE(big_endian_is_refused_by_name) {
    Instr i;                                                                    // a record that somebody else filled
    i.op = Op::Setend;
    i.imm = 1;
    const Emitted e(i);
    CHECK(e.taken && mentions(e.unit.problems, "setend be"));
    CHECK(e.text.find("A32_UNIMPLEMENTED") != std::string::npos);

    Unit unit;                                                                  // and from the words of a program, through the whole front end
    program_of(unit, {0xF1010200, 0xE12FFF1E});
    unit.program.functions.push_back({kPlace, 0, "swaps", false});
    a32::translate(unit);
    CHECK(mentions(unit.problems, "setend be"));
    CHECK(unit.code.at(kPlace).find("A32_UNDEFINED(0x1000u, 0xF1010200u);") != std::string::npos);
}
// One statement has no braces, several have; the names inside stay there.
TEST_CASE(inside_a_function) {
    Unit unit;
    program_of(unit, {0xE6EF0072, 0x16510F92, 0xE0410392, 0xF8BD0A00});         // uxtb, uadd8ne, umaal, rfeia sp!
    unit.program.functions.push_back({kPlace, 0, "f", false});
    unit.options.comments = false;
    a32::translate(unit);
    CHECK_EQ(unit.problems.size(), 0u);
    const std::string& text = unit.code.at(kPlace);
    CHECK(text.find("\n    c.r[0] = a32_uxtb(c.r[2]);\n") != std::string::npos);
    CHECK(text.find("    if (!c.z) {\n        c.r[0] = a32_uadd8(c.r[1], c.r[2], c.ge);\n    }\n") != std::string::npos);
    CHECK(text.find("    {\n        const uint64_t v = a32_umaal(c.r[2], c.r[3], c.r[0], c.r[1]);\n") != std::string::npos);
    CHECK(text.find("        A32_RFE(a);\n    }\n}\n") != std::string::npos);     // and nothing behind it
}

TEST_MAIN_BEGIN
RUN(statements);
RUN(every_word);
RUN(polls_after_cps);
RUN(big_endian_is_refused_by_name);
RUN(inside_a_function);
TEST_MAIN_END
