// Code in memory as the tool sees it: which instructions of a block are found, where it is cut, the shapes of the transfer routine, and the C++ and the report that come out. (That the C++ does what the processor does is
// for test_ram_guests, _each and _random.)
#include "emit/ram.hpp"
#include "emit_bench.hpp"
#include "nue_test.h"

#include <algorithm>
#include <initializer_list>

using namespace nue::legacy::sm83;
using namespace nue::legacy::sm83::recomp;
using namespace nue::legacy::sm83::test;

static RamCode block(uint16_t address, std::vector<uint8_t> bytes, std::set<uint16_t> changes = {}) {
    RamCode r;
    r.address = address;
    r.bytes = std::move(bytes);
    r.changes = std::move(changes);
    return r;
}
static bool has(const RamPiece& p, std::initializer_list<unsigned> offsets) {
    if (p.code.size() != offsets.size()) return false;
    return std::all_of(offsets.begin(), offsets.end(), [&](unsigned n) { return p.code.count(uint16_t(n)) != 0; });
}
static const Analysis kNothing{};

// Routines behind each other are pieces of their own, what belongs together is one, and data between them is not compared.
TEST_CASE(pieces) {
    Config c;
    //          LD A,(HL); AND A,A; JR Z,+3 | 11 22 33 | INC B; RET || INC C; JP NZ,C00A; RET
    c.ram_code = {block(0xC000, {0x7E, 0xA7, 0x28, 0x03, 0xDD, 0xDD, 0xDD, 0x04, 0xC9, 0x00, 0x0C, 0xC2, 0x0A, 0xC0, 0xC9})};
    std::vector<RamPiece> p = ram_pieces(c, kNothing);
    // The jump goes over three bytes that are nothing, but where it does not go the processor would stop: the function has them as a gap.
    CHECK_EQ(p.size(), size_t(2));
    if (p.size() != 2) return;
    CHECK(p[0].address == 0xC000 && p[0].bytes.size() == 9 && has(p[0], {0, 1, 2, 7, 8}));
    CHECK(p[0].mask == (std::vector<uint8_t>{0xFF, 0xFF, 0xFF, 0xFF, 0, 0, 0, 0xFF, 0xFF}));
    CHECK(p[1].address == 0xC009 && p[1].bytes.size() == 6 && has(p[1], {0, 1, 2, 5}));

    // What a program names from elsewhere is an entrance, also in the middle of another instruction.
    Analysis a;
    const uint8_t call[3] = {0xCD, 0x01, 0xC0};
    a.code[at(0, 0x0200)] = {isa::decode(0x0200, call), Found::entry};
    c.ram_code = {block(0xC000, {0x3E, 0x04, 0x4F, 0xC9})};
    p = ram_pieces(c, a);
    CHECK_EQ(p.size(), size_t(1));
    if (p.size() == 1) CHECK(has(p[0], {0, 1, 2, 3}) && p[0].mask == std::vector<uint8_t>(4, 0xFF));

    // An operand that changes is not compared; an opcode that changes ends the line, and a jump whose target changes leads nowhere.
    c.ram_code = {block(0xFF80, {0x3E, 0x01, 0x04, 0x05, 0xC3, 0x80, 0xFF}, {1, 3, 5})};
    p = ram_pieces(c, kNothing);
    CHECK_EQ(p.size(), size_t(2));
    if (p.size() == 2) {
        CHECK(p[0].address == 0xFF80 && has(p[0], {0, 2}) && p[0].mask == (std::vector<uint8_t>{0xFF, 0, 0xFF}) && p[0].bytes[1] == 0);
        CHECK(p[1].address == 0xFF84 && has(p[1], {0}) && p[1].mask == (std::vector<uint8_t>{0xFF, 0, 0xFF}));
    }

    // Two versions of the same place stay apart, the longer one first; the same one twice is there once.
    c.ram_code = {block(0xC000, {0x04, 0xC9}), block(0xC000, {0x05, 0x04, 0xC9}), block(0xC000, {0x04, 0xC9})};
    p = ram_pieces(c, kNothing);
    CHECK_EQ(p.size(), size_t(2));
    if (p.size() == 2) CHECK(p[0].bytes.size() == 3 && p[1].bytes.size() == 2);

    // One block calls into the middle of another.
    c.ram_code = {block(0xC000, {0x3E, 0x04, 0xC9}), block(0xC100, {0xCD, 0x01, 0xC0, 0xC9})};
    p = ram_pieces(c, kNothing);
    CHECK_EQ(p.size(), size_t(2));
    if (p.size() == 2) CHECK(has(p[0], {0, 1, 2}));

    // A function has so many instructions, and not one more.
    c.ram_code = {block(0xC000, std::vector<uint8_t>(100, 0x04))};
    RamLimits limits;
    limits.instructions = 40;
    p = ram_pieces(c, kNothing, nullptr, limits);
    CHECK_EQ(p.size(), size_t(3));
    if (p.size() == 3) CHECK(p[0].code.size() == 40 && p[1].address == 0xC028 && p[2].code.size() == 20);
}

// Where other memory begins a piece ends, and an instruction that lies across is in none.
TEST_CASE(borders) {
    Config c;
    std::set<uint16_t> across;
    // CFFE: INC B; INC C | D000: INC D; JR -5 (to CFFE)
    c.ram_code = {block(0xCFFE, {0x04, 0x0C, 0x14, 0x18, 0xFB})};
    std::vector<RamPiece> p = ram_pieces(c, kNothing, &across);
    CHECK_EQ(p.size(), size_t(2));
    if (p.size() == 2) {
        CHECK(p[0].address == 0xCFFE && has(p[0], {0, 1}));
        CHECK(p[1].address == 0xD000 && has(p[1], {0, 1}));
        CHECK(holds(ram_function(p[1], "f", "b"), "SM83_LEAVE(0xCFFE)"));
        CHECK(holds(ram_function(p[0], "f", "b"), "SM83_LEAVE(0xD000)"));
    }
    CHECK(across.empty());
    for (const unsigned border : {0xA000u, 0xC000u, 0xD000u, 0xE000u, 0xF000u, 0xFE00u}) {
        across.clear();
        c.ram_code = {block(uint16_t(border - 2), {0x04, 0x3E, 0x12, 0x0C, 0xC9})};                      // LD A,12 lies across
        p = ram_pieces(c, kNothing, &across);
        CHECK(across == std::set<uint16_t>{uint16_t(border - 1)});
        CHECK(p.size() == 2 && p[0].address == border - 2 && p[0].bytes.size() == 1 && p[1].address == border + 1 && p[1].bytes.size() == 2);
    }
}

static std::vector<RamPiece> in_rom(std::initializer_list<uint8_t> bytes, size_t offset = 0x0200) {
    std::vector<uint8_t> rom(0x10000, 0xFF);
    std::copy(bytes.begin(), bytes.end(), rom.begin() + std::ptrdiff_t(offset));
    return transfer_pieces(rom);
}
static size_t longest(const std::vector<RamPiece>& p) { return p.empty() ? 0 : p[0].bytes.size(); }

TEST_CASE(transfer_routines) {
    const std::vector<RamPiece> usual = in_rom({0x3E, 0xC1, 0xE0, 0x46, 0x3E, 0x28, 0x3D, 0x20, 0xFD, 0xC9}, 0x8123);
    CHECK_EQ(usual.size(), size_t(6));                             // one for each instruction
    if (usual.size() == 6) {
        CHECK(usual[0].address == 0 && has(usual[0], {0, 2, 4, 6, 7, 9}));
        CHECK(usual[0].bytes == (std::vector<uint8_t>{0x3E, 0, 0xE0, 0x46, 0x3E, 0, 0x3D, 0x20, 0xFD, 0xC9}));
        CHECK(usual[0].mask == (std::vector<uint8_t>{0xFF, 0, 0xFF, 0xFF, 0xFF, 0, 0xFF, 0xFF, 0xFF, 0xFF}));
        CHECK_STR(usual[0].from.c_str(), "02:4123");
        CHECK(usual[5].bytes == std::vector<uint8_t>{0xC9} && usual[5].from.empty());
    }
    // As the common libraries have it, with everything that may stand around it.
    CHECK_EQ(longest(in_rom({0xE2, 0x05, 0x20, 0xFD, 0xC9})), size_t(5));
    CHECK_EQ(longest(in_rom({0xE0, 0x46, 0x3E, 0x28, 0x3D, 0x20, 0xFD, 0xC9})), size_t(8));
    CHECK_EQ(longest(in_rom({0xF3, 0xF5, 0x3E, 0xC2, 0xE0, 0x46, 0x3E, 0x28, 0x3D, 0x20, 0xFD, 0xF1, 0x00, 0xFB, 0xC9})), size_t(15));
    CHECK_EQ(longest(in_rom({0x0E, 0x46, 0x3E, 0xC0, 0x06, 0x28, 0xE2, 0x05, 0x20, 0xFD, 0xD9})), size_t(11));
    // Nearly.
    CHECK(in_rom({0xE0, 0x46, 0x3E, 0x28, 0x3D, 0x20, 0xFE, 0xC9}).empty());                             // waits for ever
    CHECK(in_rom({0xE0, 0x46, 0x06, 0x28, 0x3D, 0x20, 0xFD, 0xC9}).empty());                             // counts another register than it loads
    CHECK(in_rom({0xE0, 0x47, 0x3E, 0x28, 0x3D, 0x20, 0xFD, 0xC9}).empty());                             // a palette
    CHECK(in_rom({0xE0, 0x46, 0x3E, 0x28, 0x3D, 0x20, 0xFD, 0x04, 0xC9}).empty());
    CHECK(in_rom({0xE0, 0x46, 0x3E, 0x28, 0x3D, 0x20, 0xFD, 0xC9}, 0x3FFB).empty());                     // over the end of a bank
    CHECK(in_rom({0xE0, 0x46, 0x3E}, 0xFFFD).empty());                                                  // and of the ROM

    // Two of the same shape are one, with both places.
    std::vector<uint8_t> rom(0x8000, 0);
    for (const size_t place : {size_t(0x0200), size_t(0x4200)}) {
        const uint8_t bytes[] = {0x3E, uint8_t(place >> 8), 0xE0, 0x46, 0x3E, 0x28, 0x3D, 0x20, 0xFD, 0xC9};
        std::copy(std::begin(bytes), std::end(bytes), rom.begin() + std::ptrdiff_t(place));
    }
    const std::vector<RamPiece> two = transfer_pieces(rom);
    CHECK_EQ(two.size(), size_t(6));
    if (!two.empty()) CHECK_STR(two[0].from.c_str(), "00:0200, 01:4200");
}

TEST_CASE(anywhere) {
    const std::vector<RamPiece> p = in_rom({0x3E, 0xC1, 0xE0, 0x46, 0x3E, 0x28, 0x3D, 0x20, 0xFD, 0xC9});
    if (p.size() != 6) { CHECK(false); return; }
    const std::string whole = ram_function(p[0], "f", "b[0]");
    CHECK(holds(whole, "static void f(Context& c) {\n    const uint16_t base = c.pc;\n    goto E_0000;\nL_0000: SM83_BOUNDARY(base + 0)\nE_0000: { const uint16_t n = peek(c, uint16_t(base + 1)); tick(c, 2); c.a = uint8_t(n); }"));
    CHECK(holds(whole, "E_0002: { tick(c, 2); write(c, 0xFF46, c.a); }  "));                               // registers are not where the code is
    CHECK(holds(whole, "E_0007: { tick(c, 2); if (ops::when<0>(c)) { tick(c, 1); goto L_0006; } }"));
    const std::string rest = ram_function(p[4], "f", "b[4]");      // from the JR on: the DEC before it is not known to be there
    CHECK(holds(rest, "E_0000: { tick(c, 2); if (ops::when<0>(c)) { tick(c, 1); SM83_LEAVE(base - 1) } }"));
    CHECK_EQ(count(rest, "SM83_BOUNDARY"), 2u);
    // A write that nobody knows the address of is followed by a look at the piece.
    const std::vector<RamPiece> q = in_rom({0xF5, 0xE2, 0x05, 0x20, 0xFD, 0xF1, 0xC9});
    if (q.empty()) { CHECK(false); return; }
    const std::string careful = ram_function(q[0], "f", "b[0]");
    CHECK(holds(careful, "E_0000: { { tick(c, 2); ops::push(c, ops::af(c)); } SM83_STILL_THERE(b[0], base + 0, base + 1) }"));
    CHECK(holds(careful, "E_0001: { { tick(c, 1); write(c, uint16_t(0xFF00 | c.c), c.a); } SM83_STILL_THERE(b[0], base + 0, base + 2) }"));
}

// When a function looks at its bytes again.
TEST_CASE(writes) {
    const auto text = [](uint16_t address, std::vector<uint8_t> bytes, std::set<uint16_t> changes = {}) {
        Config c;
        bytes.push_back(0xC9);
        c.ram_code = {block(address, std::move(bytes), std::move(changes))};
        const std::vector<RamPiece> p = ram_pieces(c, kNothing);
        return p.size() == 1 ? ram_function(p[0], "f", "b") : std::string();
    };
    const auto looks = [](const std::string& t) { return count(t, "SM83_STILL_THERE"); };
    CHECK(holds(text(0xC000, {0x77}), "E_C000: { const uint16_t to = hl(c); { tick(c, 1); write(c, hl(c), c.a); } if (uint16_t((to & 0xDFFF) - 0xC000) < 2) { SM83_STILL_THERE(b, 0xC000, 0xC001) } }"));
    CHECK(holds(text(0xE000, {0x02}), "const uint16_t to = bc(c); { tick(c, 1); write(c, bc(c), c.a); } if (uint16_t((to & 0xDFFF) - 0xC000) < 2)"));
    CHECK(holds(text(0xFF80, {0x12}), "const uint16_t to = de(c); { tick(c, 1); write(c, de(c), c.a); } if (uint16_t(to - 0xFF80) < 2)"));
    CHECK(holds(text(0xA000, {0xE2}), "const uint16_t to = uint16_t(0xFF00 | c.c); "));
    CHECK(holds(text(0xA000, {0x34}), " if ((to & 0xE000) == 0xA000) { SM83_STILL_THERE(b, 0xA000, 0xA001) } }"));
    CHECK(holds(text(0xD100, {0xC5}), "const uint16_t to = uint16_t(c.sp - 2); { tick(c, 2); ops::push(c, bc(c)); } if (uint16_t((to & 0xDFFF) - 0xD100) < 2 || uint16_t(((to + 1) & 0xDFFF) - 0xD100) < 2)"));
    // LD (n16),A: known before it runs. In the block of four bytes at C100, before, behind, through the echo, and in cartridge memory, which can be there more than once.
    CHECK_EQ(looks(text(0xC100, {0xEA, 0x03, 0xC1})), 1u);
    CHECK_EQ(looks(text(0xC100, {0xEA, 0xFF, 0xC0})), 0u);
    CHECK_EQ(looks(text(0xC100, {0xEA, 0x04, 0xC1})), 0u);
    CHECK_EQ(looks(text(0xC100, {0xEA, 0x02, 0xE1})), 1u);
    CHECK_EQ(looks(text(0xE100, {0xEA, 0x02, 0xC1})), 1u);
    CHECK_EQ(looks(text(0xA100, {0xEA, 0x00, 0xB9})), 1u);
    CHECK_EQ(looks(text(0xA100, {0xEA, 0x00, 0xC1})), 0u);
    CHECK_EQ(looks(text(0xC100, {0x08, 0xFF, 0xC0})), 1u);         // LD (n16),SP: its second byte
    CHECK_EQ(looks(text(0xC100, {0x08, 0xFE, 0xC0})), 0u);
    CHECK_EQ(looks(text(0xFF90, {0xE0, 0x90})), 1u);
    CHECK_EQ(looks(text(0xFF90, {0xE0, 0x46})), 0u);
    CHECK_EQ(looks(text(0xC100, {0xCB, 0xC6})), 1u);               // SET 0,(HL)
    CHECK_EQ(looks(text(0xC100, {0xCB, 0x46})), 0u);               // BIT 0,(HL)
    CHECK_EQ(looks(text(0xC100, {0x7E, 0x09, 0xE1, 0x3C})), 0u);
    // An operand that changes, on one side or on both.
    CHECK(holds(text(0xC000, {0xEA, 0x00, 0xC1}, {1}), "E_C000: { const uint16_t n = uint16_t(0xC1 << 8 | peek(c, uint16_t(0xC001))); const uint16_t to = n; tick(c, 3); write(c, n, c.a); if (uint16_t((to & 0xDFFF) - 0xC000) < 4)"));
    CHECK(holds(text(0xC000, {0xEA, 0x00, 0xC1}, {1}), " // LD (n16),A\n"));
    CHECK(holds(text(0xC000, {0x21, 0x00, 0x00}, {1, 2}), "n = uint16_t(peek(c, uint16_t(0xC002)) << 8 | peek(c, uint16_t(0xC001))); tick(c, 3); set_hl(c, n); }"));
    CHECK(holds(text(0xC000, {0x20, 0x00}, {1}), "tick(c, 2); if (ops::when<0>(c)) { tick(c, 1); SM83_LEAVE(0xC002 + int8_t(n)) } }"));
    CHECK(holds(text(0xC000, {0xDC, 0x00, 0x00}, {1}), "tick(c, 3); if (ops::when<3>(c)) { tick(c, 1); ops::push(c, uint16_t(0xC003)); SM83_LEAVE(n) } }"));
}

TEST_CASE(file_and_report) {
    Bench b("@0:0100\nCALL C000\nRET\n@0:0200\nLD A,C1\nLDH (46),A\nLD A,28\nDB 3D,20,FD,C9\n", 2);
    b.config.prefix = "x_";
    b.config.ram_code = {block(0xFF80, {0xC3, 0x00, 0x40}, {1, 2}), block(0xC000, {0x04, 0xC9}), block(0xC000, {0x05, 0xC9}), block(0xCFFF, {0x3E, 0x00, 0x04, 0xC9})};
    b.config.ram_code[1].wram_bank = 0;
    const RamFile f = ram_file(b.config, b.analysis, "// start\n");
    CHECK_EQ(f.blocks, 10u);
    CHECK(f.text.compare(0, 9, "// start\n") == 0);
    CHECK_EQ(count(f.text, "\nstatic void "), 10u);
    // The table: what stands anywhere first, then by address.
    size_t before = f.text.find("\nconst RamBlock x_ram_blocks[] = {\n");
    CHECK(before != std::string::npos && f.text.find("\nextern const RamBlock x_ram_blocks[];\n") < before);
    for (const char* row : {"    {0x0000, 10, x_sm83_anywhere_1_bytes, x_sm83_anywhere_1_mask, 0, x_sm83_anywhere_1, nullptr},\n", "    {0x0000, 1, x_sm83_anywhere_6_bytes,",
                            "    {0xC000, 2, x_sm83_ram_C000_bytes, x_sm83_ram_C000_mask, 0, x_sm83_ram_C000, x_sm83_ram_C000_entries},\n", "    {0xC000, 2, x_sm83_ram_C000_2_bytes,", "    {0xD001, 2, x_sm83_ram_D001_bytes,",
                            "    {0xFF80, 3, x_sm83_ram_FF80_bytes,"}) {
        const size_t here = f.text.find(row);
        CHECK(here != std::string::npos && here > before);
        if (here == std::string::npos) std::printf("  not there: %s\n", row);
        before = here;
    }
    CHECK(holds(f.text, "static const uint8_t x_sm83_ram_C000_bytes[] = {0x04, 0xC9,};\nstatic const uint8_t x_sm83_ram_C000_mask[] = {0xFF, 0xFF,};\nstatic const uint8_t x_sm83_ram_C000_entries[] = {0x01, 0x01,};\n"));
    CHECK(holds(f.text, "static void x_sm83_ram_FF80(Context& c) {\n    switch (c.pc) {\n        case 0xFF80: goto E_FF80;\n        default: step(c); return;\n    }\n"));

    CHECK(holds(f.report, "\nCode in memory: 4 blocks given, 10 translated\n"));
    CHECK(holds(f.report, "  anywhere      6 instructions, a transfer to object memory, from 00:0200\n"));
    CHECK(holds(f.report, "  C000 to C001  2 instructions\n"));
    CHECK(holds(f.report, "  FF80 to FF82  1 instructions, operands that change: FF81 FF82\n"));
    CHECK(holds(f.report, "  CFFF  lies across two kinds of memory: left to the interpreter\n"));
    CHECK_EQ(count(f.report, "anywhere"), 1u);

    b.analysis.unresolved.clear();
    const Output o{b.config, b.analysis, {}, {}};
    CHECK(holds(report_text(o, f), f.report));
    CHECK(holds(program_text(o, f), "\nextern const RamBlock x_ram_blocks[];\n"));
    CHECK(holds(program_text(o, f), "views, functions, x_ram_blocks, 10\n};"));

    // Nothing in memory: a file without functions, and no word about it.
    Bench none("@0:0100\nRET\n", 2);
    const RamFile empty = ram_file(none.config, none.analysis, "// start\n");
    CHECK(empty.text == "// start\n" && empty.blocks == 0 && empty.report.empty());
}

TEST_MAIN_BEGIN
RUN(pieces);
RUN(borders);
RUN(transfer_routines);
RUN(anywhere);
RUN(writes);
RUN(file_and_report);
TEST_MAIN_END
