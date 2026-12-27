// Vector unit 0 in macro mode through the whole path, the part that does not calculate: moves, control registers, integer registers, the unit's data memory, its programs, the branches (the guest is the one of
// test_ee_float_vu0). The truth: ps2autotests, tests/cpu/vu0_macro (ISC, commit 97469ffb): integer.expected whole, as ee_float_vu0_integer.expected, and lines of transfer.expected. The addresses of the unit's memory
// and of its window on unit 1: the notes in emit/vu0.cpp and ops/vu0.hpp.
#include "ee_float_records.hpp"
#include "ee_float_vu0_machine.hpp"
#include "ee_float_vu0_operations.hpp"

using namespace nue::legacy::mips;
using namespace nue::legacy::mips::test;

// ee_float_vu0_integer.expected: "viadd 57005, 3855: edbc (no flag changes)", "viaddi CVI_S16_MAX, 15: 800e ...", "viadd -> $0: 0000"
TEST_CASE(integers) {
    UnitMachine m;
    const struct { const char* name; uint32_t value; } constants[] = {{"CVI_ZERO", 0}, {"CVI_S16_MAX", 0x7FFF}, {"CVI_S16_MIN", 0x8000}, {"CVI_S32_MAX", 0xFFFF}, {"CVI_S32_MIN", 0}, {"CVI_S64_MAX", 0xFFFF},
                                                                      {"CVI_S64_MIN", 0}, {"CVI_NEGONE", 0xFFFF}, {"CVI_ONE", 1}, {"CVI_GARBAGE1", 0x1337}, {"CVI_GARBAGE2", 0xBEEF}};
    const auto number = [&](const std::string& word) -> uint32_t {
        for (const auto& c : constants) if (word == c.name) return c.value;
        return uint32_t(std::strtoll(word.c_str(), nullptr, 10));
    };
    unsigned seen = 0;
    for (const std::string& line : recorded_lines(NUE_EE_FLOAT_RECORDS "/ee_float_vu0_integer.expected")) {
        if (line.compare(0, 2, "  ") != 0) continue;
        const size_t space = line.find(' ', 2), colon = line.find(": "), comma = line.find(", ");
        const std::string name = line.substr(2, space - 2);
        const uint32_t wanted = uint32_t(std::strtoul(line.c_str() + colon + 2, nullptr, 16));
        m.ctx.vu_mac = 0x1234;
        m.ctx.vu_status = 0x567;
        ++seen;
        if (line.find("-> $0") != std::string::npos) { expect(m.call(name + "_to_zero", 0xDEAD, 0x7331), wanted, line); continue; }
        const uint32_t x = number(line.substr(space + 1, comma - space - 1)), y = number(line.substr(comma + 2, colon - comma - 2));
        if (name == "viaddi") {
            const int n = int(int32_t(y));
            expect(m.call(name + (n < 0 ? "_minus_" : "_") + std::to_string(n < 0 ? -n : n), x), wanted, line);
        } else {
            expect(m.call(name, x, y), wanted, line);
            expect(m.call(name + "_to_first", x, y), wanted, line + " over its first operand");
        }
        CHECK_EQ(m.ctx.vu_mac, 0x1234u);
        CHECK_EQ(m.ctx.vu_status, 0x567u);
    }
    CHECK_EQ(seen, 106u);
}

// tests/cpu/vu0_macro/transfer.expected
TEST_CASE(moves_and_control_registers) {
    UnitMachine m;
    const auto general = [&](unsigned n) { Vec4 v; std::memcpy(&v, &m.ctx.r[n], 16); return v; };
    const Vec4 pattern[3] = {vec(0x45678123, 0x9ABCDEF0, 0xDEADBEEF, 0xC0DE1337), vec(0x23456789, 0xABCDEF01, 0xBEEFDEAD, 0xC0DEC0DE), vec(0x8899AABB, 0xCCDDEEFF, 0x00112233, 0x44556677)};
    const uint32_t at = kData + 0x100;                  // the middle one
    for (uint32_t k = 0; k < 3; ++k) m.set_quad(at - 16 + 16 * k, pattern[k]);
    // "lqc2 +0: c0dec0de beefdead abcdef01 23456789", "+16: 44556677 ...", "-16: c0de1337 ...", "lqc2 -> $vf0: 3f800000 00000000 00000000 00000000"
    m.call("lqc2_0", at);
    expect(m.ctx.vf[3], pattern[1], "lqc2");
    m.call("lqc2_16", at);
    expect(m.ctx.vf[3], pattern[2], "lqc2 +16");
    m.call("lqc2_minus_16", at);
    expect(m.ctx.vf[3], pattern[0], "lqc2 -16");
    m.call("lqc2_to_zero", at);
    m.call("lqc2_to_zero", 0x10004000);                                         // the load is made all the same: here it empties a FIFO
    CHECK_EQ(m.device_loads, 1u);
    m.ctx.vf[1] = vec(1, 2, 3, 4);
    m.call("sqc2_0", at);
    expect(m.quad(at), m.ctx.vf[1], "sqc2");
    m.call("sqc2_16", at);
    expect(m.quad(at + 16), m.ctx.vf[1], "sqc2 +16");
    m.call("sqc2_minus_16", at);
    expect(m.quad(at - 16), m.ctx.vf[1], "sqc2 -16");
    m.call("sqc2_zero", at);
    expect(m.quad(at), kConstant, "sqc2 of vf0");

    // "qmfc2: 3f800000 00000000 00000000 00000000", "qmfc2 -> $0: 0", "qmtc2 -> $vf0: 3f800000 ..."
    m.ctx.vf[1] = pattern[2];
    m.run("qmfc2");
    expect(general(2), pattern[2], "qmfc2");
    m.run("qmfc2_constant");
    expect(general(2), kConstant, "qmfc2 of vf0");
    expect(general(0), Vec4{}, "qmfc2 to $0");
    std::memcpy(&m.ctx.r[4], &pattern[0], 16);
    m.ctx.vf[4] = kGarbage;
    m.run("qmtc2");
    expect(m.ctx.vf[3], pattern[0], "qmtc2");
    expect(m.ctx.vf[4], Vec4{}, "qmtc2 of $0");

    // "cfc2: 12345678 12345678 ffffffff ffffffff": the upper half stays, the sign goes into the upper word
    m.ctx.vu_i.u32 = 0xFFFFFFFF;
    m.ctx.r[2] = Reg128{{0, 0x1234567812345678ull}};
    m.run("cfc2_21");
    expect(general(2), vec(0xFFFFFFFF, 0xFFFFFFFF, 0x12345678, 0x12345678), "cfc2");
    m.run("cfc2_to_zero");
    expect(general(0), Vec4{}, "cfc2 to $0");

    // "ctc2 -> vi00: 00000000", ... : what is read after 0xFFFFFFFF was written
    m.ctx.vu_mac = m.ctx.vu_status = m.ctx.vu_clip = 0;
    const struct { unsigned n; uint32_t value; } recorded[] = {{0, 0}, {1, 0xFFFF}, {16, 0xFC0}, {17, 0}, {18, 0xFFFFFF}, {19, 0x2E30}, {20, 0x7FFFFF}, {21, 0xFFFFFFFF}, {22, 0xFFFFFFFF}, {23, 0}, {24, 0xC0C}, {25, 0}, {27, 0xFFFF}};
    CHECK(m.asked.empty());
    for (const auto& r : recorded) expect(m.call("ctc2_" + std::to_string(r.n), 0xFFFFFFFF), r.value, "control register " + std::to_string(r.n));
    CHECK(m.asked.empty());
    for (unsigned n = 2; n < 16; ++n) {
        expect(m.call("ctc2_" + std::to_string(n), 0x12340000 + n), n, "an integer register");
        CHECK_EQ(m.ctx.vi[n], n);
    }
    m.ctx.vu_status = 0xFFF;
    expect(m.call("ctc2_16", 0), 0x03F, "status: only the bits that stay can be written");
    m.ctx.vu_tpc = 0x1F;                                                        // "TPC's value after executing VU subroutine: 0000001f"
    expect(m.call("ctc2_26", 0x55), 0x1F, "where the last program stopped");

    // 28, 29, 31 and the reserved 30 are the bridge's: "ctc2 -> vi28: 00000000", "vi29: 00000000", "vi31: 0000ffff"
    for (const unsigned n : {28u, 29u, 30u, 31u}) {
        m.asked.clear();
        m.answer = 0x1000 + n;
        expect(m.call("ctc2_" + std::to_string(n), 0x0202), 0x1000 + n, "a control register of the bridge's");
        const bool written = n == 28 || n == 31;
        CHECK_EQ(m.asked.size(), written ? size_t(2) : size_t(1));
        if (written) CHECK(m.asked[0].what == Cop2::write_control && m.asked[0].reg == n && m.asked[0].value == 0x0202);
        CHECK(m.asked.back().what == Cop2::read_control && m.asked.back().reg == n);
    }

    // The forms with .i wait first
    m.asked.clear();
    m.answer = 0;
    m.ctx.vi[5] = 0x8005;
    std::memcpy(&m.ctx.r[4], &pattern[1], 16);
    m.run("interlocked");
    CHECK_EQ(m.asked.size(), size_t(5));
    for (const UnitMachine::Asked& a : m.asked) CHECK(a.what == Cop2::wait);
    expect(general(2), pattern[2], "qmfc2.i");
    expect(m.ctx.vf[3], pattern[1], "qmtc2.i");
    CHECK(m.ctx.r[3].u64[0] == 0x8005u);
    CHECK_EQ(m.ctx.vi[6], 0x6789u);

    m.ctx.vi[5] = 0x8001;
    m.ctx.vf[4] = kGarbage;
    m.run("vmfir");                                                             // with its sign, as a whole number
    expect(m.ctx.vf[3], vec(0xFFFF8001, 0xFFFF8001, 0xFFFF8001, 0xFFFF8001), "vmfir");
    expect(m.ctx.vf[4], vec(0x1337, 0, 0x1339, 0x133A), "vmfir.y of vi0");
    m.ctx.vf[1] = pattern[0];
    const char* const names[4] = {"x", "y", "z", "w"};
    for (unsigned n = 0; n < 4; ++n) {
        m.run(std::string("vmtir_") + names[n]);
        CHECK_EQ(m.ctx.vi[5], pattern[0].u32[n] & 0xFFFF);
    }
}

TEST_CASE(data_memory_of_the_unit) {
    UnitMachine m;
    const auto fill = [&] { for (uint32_t q = 0; q < 256; ++q) m.set_quad(kUnitData + 16 * q, vec(4 * q, 4 * q + 1, 4 * q + 2, 0xABCD0000 + 4 * q + 3)); };
    const auto stored = [&](uint32_t q) { return m.quad(kUnitData + 16 * q); };
    const auto merged = [](const Vec4& before, const Vec4& v, unsigned dest) { Vec4 r = before; for (unsigned n = 0; n < 4; ++n) if (dest >> (3 - n) & 1) r.u32[n] = v.u32[n]; return r; };
    fill();
    // Addresses are quadwords, and begin again after 256 of them; from 0x400 on they are unit 1
    for (const uint32_t start : {0u, 1u, 0xFFu, 0x100u, 0x1FFu, 0x305u, 0x800u, 0xFFFFu}) for (const DestName& d : kDests) {
        const std::string ending = std::string("_") + d.name;
        const uint32_t before = uint16_t(start - 1), at = start & 0xFF, below = before & 0xFF;
        const bool elsewhere = (start & 0x400) != 0, elsewhere_below = (before & 0x400) != 0;
        if (!elsewhere) {
            const Vec4 there = stored(at);
            m.ctx.vf[3] = kGarbage;
            m.ctx.vi[5] = uint16_t(start);
            m.run("vlqi" + ending);
            expect(m.ctx.vf[3], merged(kGarbage, there, d.dest), "vlqi" + ending);
            CHECK_EQ(m.ctx.vi[5], uint16_t(start + 1));
            m.ctx.vf[3] = vec(0xFF800001, 2, 3, 4);
            m.ctx.vi[5] = uint16_t(start);
            m.run("vsqi" + ending);
            expect(stored(at), merged(there, m.ctx.vf[3], d.dest), "vsqi" + ending);
            CHECK_EQ(m.ctx.vi[5], uint16_t(start + 1));
        }
        fill();
        if (!elsewhere_below) {
            const Vec4 there = stored(below);
            m.ctx.vf[3] = kGarbage;
            m.ctx.vi[5] = uint16_t(start);
            m.run("vlqd" + ending);
            expect(m.ctx.vf[3], merged(kGarbage, there, d.dest), "vlqd" + ending);
            CHECK_EQ(m.ctx.vi[5], before);
            m.ctx.vf[3] = vec(1, 0x7F800001, 3, 4);
            m.ctx.vi[5] = uint16_t(start);
            m.run("vsqd" + ending);
            expect(stored(below), merged(there, m.ctx.vf[3], d.dest), "vsqd" + ending);
            CHECK_EQ(m.ctx.vi[5], before);
        }
        fill();
    }
    CHECK(m.asked.empty());
    // vf0 and vi0
    m.ctx.vf[3] = kGarbage;
    m.ctx.vi[5] = 7;
    m.run("vlqi_of_zero");
    expect(m.ctx.vf[3], stored(0), "vlqi of vi0");
    CHECK_EQ(m.ctx.vi[5], 8);
    m.run("vlqd_of_zero");
    CHECK_EQ(m.ctx.vi[5], 7);
    m.ctx.vf[3] = vec(9, 8, 7, 6);
    m.run("vsqi_of_zero");
    expect(stored(7), kConstant, "vsqi of vf0");
    expect(stored(0), m.ctx.vf[3], "vsqi to vi0");
    CHECK_EQ(m.ctx.vi[5], 8);
    fill();
    m.run("vsqd_of_zero");
    expect(stored(7), kConstant, "vsqd of vf0");
    CHECK_EQ(m.ctx.vi[5], 7);
    fill();
    // One lane, of which an integer register takes the lower half; stored, the upper half is 0
    const char* const names[4] = {"_x", "_y", "_z", "_w"};
    for (unsigned n = 0; n < 4; ++n) {
        m.ctx.vi[5] = 0x123;
        m.ctx.vi[6] = 0;
        m.run(std::string("vilwr") + names[n]);
        CHECK_EQ(m.ctx.vi[6], uint16_t(4 * 0x23 + n));
        const Vec4 before = stored(0x23);
        m.ctx.vi[6] = 0xFEDC;
        m.run(std::string("viswr") + names[n]);
        expect(stored(0x23), merged(before, vec(0xFEDC, 0xFEDC, 0xFEDC, 0xFEDC), 8u >> n), "viswr");
        CHECK_EQ(m.ctx.vi[5], 0x123);
    }
    m.run("vilwr_to_zero");

    // From 0x400 on: the registers of unit 1, a lane at a time through the bridge. 0x422 is vi2 there
    m.ctx.vi[5] = 0x422;
    m.ctx.vf[3] = kGarbage;
    m.run("vlqi_xz");
    expect(m.ctx.vf[3], vec(0xF0000088, 0x1338, 0xF000008A, 0x133A), "vlqi from unit 1");
    CHECK_EQ(m.asked.size(), size_t(2));
    CHECK_EQ(m.ctx.vi[5], 0x423);
    m.asked.clear();
    m.ctx.vf[3] = vec(5, 6, 7, 8);
    m.run("vsqd_xyzw");
    CHECK_EQ(m.ctx.vi[5], 0x422);
    CHECK_EQ(m.asked.size(), size_t(4));
    for (uint32_t n = 0; n < m.asked.size(); ++n) CHECK(m.asked[n].what == Cop2::write_unit1 && m.asked[n].reg == 0x88 + n && m.asked[n].value == 5 + n);
    m.asked.clear();
    m.ctx.vi[6] = 0x4321;
    m.run("viswr_w");
    CHECK(m.asked.size() == 1 && m.asked[0].what == Cop2::write_unit1 && m.asked[0].reg == 0x8B && m.asked[0].value == 0x4321);
}

TEST_CASE(programs_and_branches) {
    UnitMachine m;
    m.run("vcallms");
    CHECK(m.asked.size() == 1 && m.asked[0].what == Cop2::start_program && m.asked[0].value == 0x1238);
    m.asked.clear();
    m.call("vcallmsr", 0x0123);                                                  // the register counts in units of 8 bytes
    CHECK(m.asked.size() == 1 && m.asked[0].what == Cop2::start_program && m.asked[0].value == 0x0918);
    // The condition is bit 8 of register 29: vector unit 1 is running
    for (const uint64_t running : {uint64_t(0), uint64_t(0x100), uint64_t(0xFEFF)}) {
        m.asked.clear();
        m.answer = running;
        const bool yes = (running & 0x100) != 0;
        CHECK_EQ(m.call("bc2t"), yes ? 101u : 100u);
        CHECK_EQ(m.call("bc2f"), yes ? 100u : 101u);
        CHECK_EQ(m.call("bc2tl"), yes ? 101u : 0u);
        CHECK_EQ(m.call("bc2fl"), yes ? 0u : 101u);
        CHECK_EQ(m.asked.size(), size_t(4));
        for (const UnitMachine::Asked& a : m.asked) CHECK(a.what == Cop2::read_control && a.reg == 29);
    }
}

TEST_MAIN_BEGIN
RUN(integers);
RUN(moves_and_control_registers);
RUN(data_memory_of_the_unit);
RUN(programs_and_branches);
TEST_MAIN_END
