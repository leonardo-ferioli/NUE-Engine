// The same programs that ran on a PlayStation 2, and the same lines that it printed: the elementary functions, the divider's delays, integer instructions, random numbers, clipping, jumps, and the data of a game.
//
// Ported from tests/vu/{test_runner,lower/{efu,fdivdelay,integer,random,branch},upper/clip,games/triace}.cpp of https://github.com/unknownbrackets/ps2autotests, commit 97469ffbed8631277b94e28d01dabd702aa97ef3, whose
// recorded output is records_*.expected here, unchanged but for the ends of the lines. ISC, copyright (c) 2014 ps2autotests project contributors: src/legacy/ps2/vu/licenses/unknownbrackets__ps2autotests.txt.
// The suite's programs are written with its own assembler; here the words come from assembler.hpp. The numbers behind the bit patterns ("/+1.28") are not compared: they depend on the C library.
#include "unit_support.hpp"

#include <cstdarg>

using namespace vu_test;

namespace {

// Runs a program as the suite does: behind it, instructions that store every register and the flags in the unit's memory, and what is printed comes from there.
class Runner {
public:
    explicit Runner(unsigned number) : unit_(number) { print("-- TEST BEGIN"); }

    // The suite's data: the same number in all lanes, or four of them, at a place in the unit's memory
    void constant(uint32_t address, const Vec4& v) { unit_.set_quad(address / 16, v); }

    Program p;
    // As the suite writes them: beside an upper half stands IADD vi0, vi0, vi0, and beside a lower one NOP
    void op(UpperWord u) { p(u, IADD(0, 0, 0)); }
    void op(UpperWord u, LowerWord l) { p(u, l); }
    void op(LowerWord l) { p(NOP, l); }

    void execute() {
        uint32_t place = kDump;
        for (uint32_t n = 0; n < 16; ++n) op(ISW(xyzw, n, int(place++), 0));
        op(IADDIU(2, 0, place));
        for (uint32_t n = 0; n < 32; ++n) op(SQ(xyzw, n, int(place++), 0));
        op(FCGET(1));
        op(ISW(xyzw, 1, int(place++), 0));
        op(FMOR(1, 0));
        op(ISW(xyzw, 1, int(place++), 0));
        op(FSOR(1, 0));
        op(ISW(xyzw, 1, int(place++), 0));
        op(NOP | E_BIT);
        op(NOP);
        for (uint32_t q = 0; q < 16 + 32 + 3; ++q) unit_.set_quad(kDump + q, same(0xCCCCCCCC));
        VuRegisters& r = unit_.vu.registers;
        r.status &= 0x3F;                                        // ctc2 clears the bits that stay, and the clip flags; MAC cannot be written
        r.clip = 0;
        status_ = r.status;
        mac_ = r.mac;
        unit_.run(p);
        p = Program();
    }
    // After a run
    uint32_t integer(uint32_t n) const { return unit_.quad(kDump + n).u32[0]; }
    std::string vector(uint32_t n) const {
        const Vec4 v = unit_.quad(kDump + 16 + n);
        return format("%08x %08x %08x %08x", v.u32[0], v.u32[1], v.u32[2], v.u32[3]);
    }
    uint32_t lane(uint32_t n, Field field) const { return unit_.quad(kDump + 16 + n).u32[field]; }
    std::string flag_changes() const {
        const uint32_t clip = unit_.quad(kDump + 48).u32[0], mac = unit_.quad(kDump + 49).u32[0], status = unit_.quad(kDump + 50).u32[0];
        if (clip == 0 && mac == mac_ && status == status_) return " (no flag changes)";
        return format(" st=+%04x,-%04x, mac=+%04x,-%04x, clip=%08x", status & ~status_, ~status & status_, mac & ~mac_, ~mac & mac_, clip);
    }

    static std::string format(const char* text, ...) {
        char line[256];
        va_list args;
        va_start(args, text);
        std::vsnprintf(line, sizeof line, text, args);
        va_end(args);
        return line;
    }
    void print(const std::string& line) { lines_.push_back(line); }

    // What was printed against the record, line by line
    void compare(const char* name, size_t wanted_lines) {
        print("-- TEST END");
        const std::vector<std::string> wanted = record(std::string(NUE_VU_RECORDS "/records_") + name + ".expected");
        CHECK_EQ(wanted.size(), wanted_lines);
        CHECK_EQ(lines_.size(), wanted_lines);
        for (size_t n = 0; n < wanted.size() && n < lines_.size(); ++n) {
            ++nue_test::checks();
            if (lines_[n] == wanted[n]) continue;
            ++nue_test::failures();
            std::printf("  FAIL %s, line %zu: \"%s\", and the console \"%s\"\n", name, n + 1, lines_[n].c_str(), wanted[n].c_str());
        }
    }

private:
    static constexpr uint32_t kDump = 0x10;                      // quadword

    static std::vector<std::string> record(const std::string& path) {
        std::FILE* f = std::fopen(path.c_str(), "rb");
        if (!f) { std::printf("cannot open %s\n", path.c_str()); std::exit(1); }
        std::vector<std::string> lines(1);
        for (int c; (c = std::fgetc(f)) != EOF;) {
            if (c == '\n') lines.emplace_back();
            else if (c != '\r') lines.back() += char(c);
        }
        std::fclose(f);
        if (lines.back().empty()) lines.pop_back();
        for (std::string& line : lines) {                        // "3fa34567/+1.28" becomes "3fa34567"
            for (size_t at = 0; (at = line.find('/', at)) != std::string::npos;) {
                if (at + 1 < line.size() && (line[at + 1] == '+' || line[at + 1] == '-')) {
                    const size_t end = line.find(' ', at);
                    line.erase(at, end == std::string::npos ? std::string::npos : end - at);
                } else {
                    ++at;
                }
            }
        }
        return lines;
    }

    Unit unit_;
    uint32_t status_ = 0, mac_ = 0;
    std::vector<std::string> lines_;
};

struct Constant { const char* name; uint32_t address; Vec4 v; };

}  // namespace

// ---------------------------------------------------------------------------------------------------- lower/efu
TEST_CASE(elementary_functions) {
    const Constant constants[] = {
        {"CVF_ZERO", 0x00, same(0)}, {"CVF_NEGZERO", 0x10, same(0x80000000)}, {"CVF_MAX", 0x20, same(0x7FFFFFFF)}, {"CVF_MIN", 0x30, same(0xFFFFFFFF)}, {"CVF_MAX_MANTISSA", 0x40, same(0x3FFFFFFF)},
        {"CVF_MAX_EXP", 0x50, same(0x7F800001)}, {"CVF_MIN_EXP", 0x60, same(0x00000001)}, {"CVF_ONE", 0x70, same(kOne)}, {"CVF_NEGONE", 0x80, same(kMinus1)}, {"CVF_GARBAGE1", 0x90, same(0x00001337)},
        {"CVF_GARBAGE2", 0xA0, same(0xDEADBEEF)}, {"CVF_INCREASING", 0xB0, bits(0x3F800000, 0x40000000, 0x40400000, 0x40800000)}, {"CVF_DECREASING", 0xC0, bits(0x40800000, 0x40400000, 0x40000000, 0x3F800000)},
        {"CVF_PI_OVER2", 0xD0, same(0x3FC90FDB)}, {"CVF_PI", 0xE0, same(0x40490FDB)}, {"CVF_3PI_OVER2", 0xF0, same(0x4096CBE4)},
    };
    Runner r(1);
    for (const Constant& c : constants) r.constant(c.address, c.v);
    // The functions of one number take z
    const struct { const char* name; LowerWord word; } functions[] = {
        {"EATAN", EATAN(1, lane_z)}, {"EATANxy", EATANxy(1)}, {"EATANxz", EATANxz(1)}, {"EEXP", EEXP(1, lane_z)}, {"ELENG", ELENG(1)}, {"ERCPR", ERCPR(1, lane_z)}, {"ERLENG", ERLENG(1)},
        {"ERSADD", ERSADD(1)}, {"ERSQRT", ERSQRT(1, lane_z)}, {"ESADD", ESADD(1)}, {"ESIN", ESIN(1, lane_z)}, {"ESQRT", ESQRT(1, lane_z)}, {"ESUM", ESUM(1)},
    };
    for (const auto& f : functions) {
        r.print(std::string(f.name) + ":");
        for (const Constant& c : constants) {
            r.op(LQ(xyzw, 1, int(c.address / 16), 0));
            r.op(f.word);
            r.op(WAITP);
            r.op(MFP(xyzw, 2));
            r.execute();
            r.print(Runner::format("  %s %s: %08x", f.name, c.name, r.lane(2, lane_x)));
        }
    }
    r.compare("efu", 223);
}

// ---------------------------------------------------------------------------------------------------- lower/fdivdelay
namespace {

using Division = LowerWord (*)(uint32_t ft, Field ftf);
LowerWord reciprocal(uint32_t ft, Field ftf) { return DIV(0, lane_w, ft, ftf); }
LowerWord reciprocal_root(uint32_t ft, Field ftf) { return RSQRT(0, lane_w, ft, ftf); }

class DividerRunner : public Runner {
public:
    DividerRunner() : Runner(0) {}

    void perform(const char* name, Division f) {
        single_waitq(name, f);
        multiple_waitq(name, f);
        single_delayed(name, f);
        multiple_delayed(name, f, 1);
        multiple_delayed(name, f, 2);
        for (unsigned n = 0; n < 3; ++n) stalled(name, f, n);
        stalled_with_branch(name, f);
    }

private:
    // Q = 1, vf16 = (0, 0, 0, 4), and vf17 = (0, 0, 0, 16) when there are two
    void begin(bool two) {
        op(DIV(0, lane_w, 0, lane_w));
        op(WAITQ);
        p.loi(4.0f);
        if (two) p.loi(16.0f, MULi(w, 16, 0));
        else op(MULi(w, 16, 0));
        if (two) op(MULi(w, 17, 0));
    }
    void read_q(uint32_t from, uint32_t to) { for (uint32_t n = from; n <= to; ++n) op(MULq(xyzw, n, 0)); }
    void finish(const std::string& title, uint32_t registers) {
        execute();
        print(title);
        for (uint32_t n = 1; n <= registers; ++n) print(format("  VF%02d: ", int(n)) + vector(n));
    }

    void single_waitq(const char* name, Division f) {
        begin(false);
        op(MULq(xyzw, 1, 0), f(16, lane_w));
        op(MULq(xyzw, 2, 0), WAITQ);
        read_q(3, 3);
        finish(format("%s single waitq:", name), 3);
    }
    void multiple_waitq(const char* name, Division f) {
        begin(true);
        op(MULq(xyzw, 1, 0), f(16, lane_w));
        op(MULq(xyzw, 2, 0), WAITQ);
        read_q(3, 3);
        op(MULq(xyzw, 4, 0), f(17, lane_w));
        op(MULq(xyzw, 5, 0), WAITQ);
        read_q(6, 6);
        finish(format("%s multiple waitq:", name), 6);
    }
    void single_delayed(const char* name, Division f) {
        begin(false);
        op(f(16, lane_w));
        read_q(1, 14);
        finish(format("%s single delayed:", name), 14);
    }
    void multiple_delayed(const char* name, Division f, unsigned which) {
        begin(true);
        op(f(16, lane_w));
        if (which == 2) read_q(1, 1);
        op(f(17, lane_w));
        read_q(which, 14);
        finish(format("%s multiple delayed (%u):", name, which), 14);
    }
    void stalled(const char* name, Division f, unsigned pairs_between) {
        begin(false);
        op(f(16, lane_w));
        op(MADD(xyzw, 30, 23, 0));
        for (unsigned n = 0; n < pairs_between; ++n) op(MULq(xyzw, 0, 0));
        op(CLIP(30, 30));
        read_q(1, 14);
        finish(format("%s stalled (%u):", name, pairs_between), 14);
    }
    void stalled_with_branch(const char* name, Division f) {
        begin(false);
        const int back = p.here();
        op(f(16, lane_w));
        op(MADD(xyzw, 30, 23, 0), IBLTZ(0, back));
        op(CLIP(30, 30));
        read_q(1, 14);
        finish(format("%s stalled with branch:", name), 14);
    }
};

}  // namespace

TEST_CASE(delays_of_the_divider) {
    DividerRunner r;
    r.perform("DIV", reciprocal);
    r.perform("SQRT", SQRT);
    r.perform("RSQRT", reciprocal_root);
    r.compare("fdivdelay", 350);
}

// ---------------------------------------------------------------------------------------------------- lower/integer
namespace {

const Constant kIntegers[] = {
    {"CVI_ZERO", 0x00, same(0)}, {"CVI_S16_MAX", 0x10, bits(0x7FFF, 0, 0, 0)}, {"CVI_S16_MIN", 0x20, bits(0xFFFF8000, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF)}, {"CVI_S32_MAX", 0x30, bits(0x7FFFFFFF, 0, 0, 0)},
    {"CVI_S32_MIN", 0x40, bits(0x80000000, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF)}, {"CVI_S64_MAX", 0x50, bits(0xFFFFFFFF, 0x7FFFFFFF, 0, 0)}, {"CVI_S64_MIN", 0x60, bits(0, 0x80000000, 0xFFFFFFFF, 0xFFFFFFFF)},
    {"CVI_NEGONE", 0x70, same(0xFFFFFFFF)}, {"CVI_ONE", 0x80, bits(1, 0, 0, 0)}, {"CVI_GARBAGE1", 0x90, bits(0x1337, 0x1338, 0x1339, 0x133A)},
    {"CVI_GARBAGE2", 0xA0, bits(0xDEADBEEF, 0xDEADBEEE, 0xDEADBEED, 0xDEADBEEC)},
};

class IntegerRunner : public Runner {
public:
    IntegerRunner() : Runner(0) { for (const Constant& c : kIntegers) constant(c.address, c.v); }

    // vi1 is the destination and holds something else before; vi2 and vi3 are the operands
    using Three = LowerWord (*)(uint32_t id, uint32_t is, uint32_t it);
    void three(const char* name, Three f) {
        print(name);
        const uint32_t numbers[][2] = {{0, 0}, {0, 1}, {1, 1}, {1, 0}, {2, 2}, {0xFFFF, 1}, {0xFFFF, 0xFFFF}, {0xDEAD, 0xFFFF}, {0xDEAD, 0x0F0F}};
        for (const auto& n : numbers) {
            set(1, 0x1337);
            set(2, n[0]);
            set(3, n[1]);
            op(f(1, 2, 3));
            report(format("  %s %u, %u: ", name, n[0], n[1]));
        }
        const char* const pairs[][2] = {{"CVI_ZERO", "CVI_ZERO"}, {"CVI_ZERO", "CVI_ONE"}, {"CVI_ONE", "CVI_ZERO"}, {"CVI_ONE", "CVI_ONE"}, {"CVI_ONE", "CVI_NEGONE"}, {"CVI_S16_MAX", "CVI_S16_MAX"},
                                        {"CVI_S16_MIN", "CVI_S16_MIN"}, {"CVI_S32_MAX", "CVI_S32_MAX"}, {"CVI_S32_MIN", "CVI_S32_MIN"}, {"CVI_S64_MAX", "CVI_S64_MAX"}, {"CVI_S64_MIN", "CVI_S64_MIN"},
                                        {"CVI_GARBAGE1", "CVI_GARBAGE2"}};
        for (const auto& n : pairs) {
            load(1, "CVI_GARBAGE1");
            load(2, n[0]);
            load(3, n[1]);
            op(f(1, 2, 3));
            report(format("  %s %s, %s: ", name, n[0], n[1]));
        }
        set(1, 0x1337);
        set(2, 0xDEAD);
        set(3, 0x7331);
        op(f(0, 2, 3));
        to_zero(name);
    }

    struct Case { const char* constant; uint32_t s; int n; };    // with the name of a constant, or null and a number
    template <class F, size_t N> void with_immediate(const char* name, F f, const Case (&cases)[N], int last) {
        print(name);
        for (const Case& c : cases) {
            if (c.constant) { load(1, "CVI_GARBAGE1"); load(2, c.constant); }
            else { set(1, 0x1337); set(2, c.s); }
            op(f(1, 2, c.n));
            report(c.constant ? format("  %s %s, %d: ", name, c.constant, c.n) : format("  %s %u, %d: ", name, c.s, c.n));
        }
        set(1, 0x1337);
        set(2, 0xDEAD);
        op(f(0, 2, last));
        to_zero(name);
    }

private:
    // How the suite makes a number of 16 bits. It takes 0xFFFF and other negative ones for something else than they are, and the record is of that
    void set(uint32_t n, uint32_t v) { op(v & 0x8000 ? ISUBIU(n, 0, v & 0x7FFF) : IADDIU(n, 0, v)); }
    void load(uint32_t n, const char* name) {
        for (const Constant& c : kIntegers) if (std::strcmp(c.name, name) == 0) op(ILW(x, n, int(c.address / 16), 0));
    }
    void report(const std::string& before) {
        execute();
        print(before + format("%04x", integer(1)) + flag_changes());
    }
    void to_zero(const char* name) {
        op(IOR(1, 0, 0));
        execute();
        print(format("  %s -> $0: %04x", name, integer(1)));
        print("");
    }
};

}  // namespace

TEST_CASE(integer_instructions) {
    IntegerRunner r;
    const IntegerRunner::Case short_cases[] = {{nullptr, 0, 0}, {nullptr, 0, 1}, {nullptr, 1, 1}, {nullptr, 0, 15}, {nullptr, 0, -16}, {nullptr, 1233, 1}, {"CVI_ZERO", 0, 0}, {"CVI_ZERO", 0, 1}, {"CVI_ONE", 0, 0},
                                         {"CVI_ONE", 0, 1}, {"CVI_ONE", 0, -1}, {"CVI_S16_MAX", 0, 15}, {"CVI_S16_MIN", 0, -16}, {"CVI_S32_MAX", 0, 15}, {"CVI_S32_MIN", 0, -16}, {"CVI_S64_MAX", 0, 15},
                                         {"CVI_S64_MIN", 0, -16}, {"CVI_GARBAGE1", 0, 3}};
    const IntegerRunner::Case long_cases[] = {{nullptr, 0, 0}, {nullptr, 0, 1}, {nullptr, 1, 1}, {nullptr, 1, 0}, {nullptr, 2, 2}, {nullptr, 0xFFFF, 1}, {nullptr, 0xFFFF, 0x7FFF}, {nullptr, 0xDEAD, 0x7FFF},
                                         {nullptr, 0xDEAD, 0x0F0F}, {"CVI_ZERO", 0, 0}, {"CVI_ZERO", 0, 1}, {"CVI_ONE", 0, 0}, {"CVI_ONE", 0, 1}, {"CVI_ONE", 0, 0x7FFF}, {"CVI_S16_MAX", 0, 0x7FFF},
                                         {"CVI_S16_MIN", 0, 0x7FFF}, {"CVI_S32_MAX", 0, 0x7FFF}, {"CVI_S32_MIN", 0, 0x7FFF}, {"CVI_S64_MAX", 0, 0x7FFF}, {"CVI_S64_MIN", 0, 0x7FFF}, {"CVI_GARBAGE1", 0, 0x1337}};
    r.three("iadd", IADD);
    r.with_immediate("iaddi", IADDI, short_cases, 7);
    r.with_immediate("iaddiu", IADDIU, long_cases, 0x7331);
    r.three("iand", IAND);
    r.three("ior", IOR);
    r.three("isub", ISUB);
    r.with_immediate("isubiu", ISUBIU, long_cases, 0x7331);
    r.compare("integer", 167);
}

// ---------------------------------------------------------------------------------------------------- lower/random
TEST_CASE(random_numbers) {
    Runner r(1);
    r.constant(0x00, bits(0x3F800000, 0x3FFFFFFF, 0x00000000, 0xFFFFFFFF));
    r.constant(0x10, bits(0x01234567, 0x89ABCDEF, 0xFEDCBA98, 0x76543210));
    const Field fields[4] = {lane_x, lane_y, lane_z, lane_w};
    for (const bool with_xor : {false, true}) {
        r.op(LQ(xyzw, 16, 1, 0));
        if (with_xor) r.op(RINIT(0, lane_x));
        for (uint32_t n = 0; n < 4; ++n) {
            r.op(with_xor ? RXOR(16, fields[n]) : RINIT(16, fields[n]));
            r.op(RGET(xyzw, 1 + n));
        }
        r.execute();
        r.print(with_xor ? "RXOR: " : "RINIT: ");
        for (uint32_t n = 1; n <= 4; ++n) r.print("  " + r.vector(n));
    }
    r.print("RNEXT:");
    for (const bool garbage : {false, true}) {
        for (uint32_t n = 0; n < 4; ++n) {
            r.print(Runner::format("  %s[VU::FIELD_%c]: ", garbage ? "CVF_GARBAGE" : "CVF_ZEROONE", "XYZW"[n]));
            r.op(LQ(xyzw, 16, garbage ? 1 : 0, 0));
            r.op(RINIT(16, fields[n]));
            for (uint32_t k = 1; k <= 4; ++k) r.op(RNEXT(xyzw, k));
            r.execute();
            for (uint32_t k = 1; k <= 4; ++k) r.print(Runner::format("    %u: ", k) + r.vector(k));
        }
    }
    r.compare("random", 53);
}

// ---------------------------------------------------------------------------------------------------- upper/clip
TEST_CASE(clipping) {
    Runner r(0);
    constexpr int full_positive = 7, full_negative = 8, half_positive = 9, half_negative = 10, zero = 11, minus_zero = 12, minus_one = 14, largest = 15, lowest = 16;
    r.constant(0x70, same(kTwo));
    r.constant(0x80, same(0xC0000000));
    r.constant(0x90, bits(kTwo, 0xC0000000, kTwo, 0xC0000000));
    r.constant(0xA0, bits(0xC0000000, kTwo, 0xC0000000, kTwo));
    r.constant(0xB0, same(0));
    r.constant(0xC0, same(0x80000000));
    r.constant(0xE0, same(kMinus1));
    r.constant(0xF0, same(kLargest));
    r.constant(0x100, same(kLowest));                            // the suite stores its registers over it: what is clipped is 0xCCCCCCCC, and the answer the same
    const struct { const char* name; int s, t; } single[] = {
        {"FULL POS x -1", full_positive, minus_one}, {"FULL NEG x -1", full_negative, minus_one}, {"HALF POS x -1", half_positive, minus_one}, {"HALF NEG x -1", half_negative, minus_one},
        {"HALF NEG x  0", half_negative, zero}, {"HALF NEG x -0", half_negative, minus_zero}, {" 0 x -0", zero, minus_zero}, {"-0 x  0", minus_zero, zero}, {"FULL POS x FULL POS", full_positive, full_positive},
        {"HALF NEG x HALF NEG", half_negative, half_negative}, {"MIN x 0", lowest, zero}, {"MAX x 0", largest, zero}, {"0 x MIN", zero, lowest}, {"0 x MAX", zero, largest},
    };
    for (const auto& c : single) {
        r.op(LQ(xyzw, 1, c.s, 0));
        r.op(LQ(xyzw, 2, c.t, 0));
        r.op(CLIP(1, 2));
        for (int n = 0; n < 3; ++n) r.op(NOP);
        r.op(FCGET(1));
        r.execute();
        r.print(Runner::format("Basic test: %s -> %04x", c.name, r.integer(1)));
    }
    const auto four = [&] {
        r.op(LQ(xyzw, 1, full_positive, 0));
        r.op(LQ(xyzw, 2, full_negative, 0));
        r.op(LQ(xyzw, 3, half_positive, 0));
        r.op(LQ(xyzw, 4, half_negative, 0));
    };
    four();
    for (uint32_t n = 1; n <= 4; ++n) r.op(CLIP(n, 0), FCGET(n));
    for (uint32_t n = 5; n <= 10; ++n) r.op(FCGET(n));
    r.execute();
    r.print("Multi test:");
    for (uint32_t n = 1; n <= 10; ++n) r.print(Runner::format("%04x", r.integer(n)));

    four();
    r.op(LQ(xyzw, 5, minus_one, 0));
    r.op(CLIP(1, 0));
    r.op(CLIP(1, 5));
    r.op(CLIP(2, 0));
    r.op(CLIP(2, 5));
    r.op(CLIP(3, 0));
    r.op(CLIP(3, 5), FCGET(1));
    r.op(CLIP(4, 0));
    r.op(CLIP(4, 5), FCGET(2));
    r.op(NOP);
    r.op(FCGET(3));
    r.op(NOP);
    r.op(FCGET(4));
    r.execute();
    r.print("Multi test 2:");
    for (uint32_t n = 1; n <= 4; ++n) r.print(Runner::format("%04x", r.integer(n)));
    r.compare("clip", 32);
}

// ---------------------------------------------------------------------------------------------------- lower/branch
TEST_CASE(jumps_with_a_link) {
    Runner r(0);
    for (const bool same_register : {false, true}) {
        const uint32_t target = 1, link = same_register ? 1 : 2, result = 3;
        const int out = r.p.label();
        r.op(IADDI(result, 0, 0));
        r.op(IADDI(target, 0, 6));
        r.op(JALR(link, target));
        r.op(NOP);
        r.op(NOP, B(out));
        r.op(NOP);
        r.op(IADDI(result, 0, 1));                               // the sixth pair
        r.p.mark(out);
        r.op(NOP);
        r.execute();
        r.print(Runner::format("  JALR /w %s regs -> targetReg: %04x returnReg: %04x resultReg: %04x", same_register ? "same" : "diff", r.integer(target), r.integer(link), r.integer(result)));
    }
    r.compare("branch", 4);
}

// ---------------------------------------------------------------------------------------------------- games/triace
TEST_CASE(data_of_a_game) {
    Runner r(0);
    r.constant(0, bits(0xB063B75B, 0x8701CE82, 0x46FCC888, 0x793CC535));
    r.op(LQ(xyzw, 1, 0, 0));
    const uint32_t numbers[9] = {0x42FECCCD, 0x42546666, 0x43D80D3E, 0xC7F079B3, 0x43A0DA10, 0x43A02666, 0x43546E14, 0x42F23333, 0x3DD3DD98};
    const Dest lanes[4] = {x, y, z, w};
    r.p.loi(numbers[0]);
    for (uint32_t n = 0; n < 4; ++n) {
        r.p.loi(numbers[2 * n + 1], MULi(lanes[n], 2, 1));
        r.p.loi(numbers[2 * n + 2], ADDi(lanes[n], 3, 2));
    }
    r.execute();
    for (uint32_t n = 1; n <= 3; ++n) r.print(r.vector(n));
    r.compare("triace", 5);
}

TEST_MAIN_BEGIN
RUN(elementary_functions);
RUN(delays_of_the_divider);
RUN(integer_instructions);
RUN(random_numbers);
RUN(clipping);
RUN(jumps_with_a_link);
RUN(data_of_a_game);
TEST_MAIN_END
