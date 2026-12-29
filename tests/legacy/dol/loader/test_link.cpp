// What each type of relocation writes, a module linked at two addresses, and the program the recompiler gets of it.
#include "nue_test.h"
#include "writers.hpp"

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <span>
#include <system_error>

using namespace nue::legacy;
using namespace nue::legacy::dol;
using namespace nue::legacy::dol::test;

namespace {
constexpr uint32_t kText = 1, kData = 2, kBss = 3, kId = 5;

// The word after the relocation; `untouched` when it was refused.
uint32_t write(RelType type, uint32_t word, uint32_t place, uint32_t target, bool* done = nullptr) {
    Bytes b = words({word, 0x55555555});
    const bool ok = relocate(type, b.data() + (place & 2), place, target);
    if (done) *done = ok;
    CHECK_EQ(get32(b, 4), 0x55555555u);
    return get32(b, 0);
}

TEST_CASE(words_and_halves) {
    CHECK_EQ(write(kAddr32, 0xAAAAAAAA, 0x80400000, 0x80123456), 0x80123456u);
    CHECK_EQ(write(kAddr16, 0x38600000, 0x80400002, 0x00001234), 0x38601234u);
    CHECK_EQ(write(kAddr16Lo, 0x38630000, 0x80400002, 0x80129ABC), 0x38639ABCu);
    CHECK_EQ(write(kAddr16Hi, 0x3C600000, 0x80400002, 0x80129ABC), 0x3C608012u);
    CHECK_EQ(write(kAddr16Ha, 0x3C600000, 0x80400002, 0x80129ABC), 0x3C608013u);       // 0x80130000 - 0x6544
    CHECK_EQ(write(kAddr16Ha, 0x3C600000, 0x80400002, 0x80127FFF), 0x3C608012u);
    CHECK_EQ(write(kAddr16Ha, 0x3C600000, 0x80400002, 0xFFFF8000), 0x3C600000u);
    for (const RelType t : {kNone, kNop, kSection, kEnd, kMarkRef}) {
        bool done = false;
        CHECK_EQ(write(t, 0x12345678, 0x80400000, 0x80500000, &done), 0x12345678u);
        CHECK(done);
    }
    bool done = true;
    CHECK_EQ(write(RelType(14), 0x12345678, 0x80400000, 0x80500000, &done), 0x12345678u);
    CHECK(!done);
}

TEST_CASE(branches) {
    constexpr uint32_t kHere = 0x80400000;
    const struct { RelType type; uint32_t word, target, result; } all[] = {
        {kRel24, 0x48000001, kHere + 0x100, 0x48000101}, {kRel24, 0x48000001, kHere - 4, 0x4BFFFFFD}, {kRel24, 0x4BFFFFFC, kHere, 0x48000000},           // what stood there goes
        {kRel24, 0x48000001, kHere + 0x1FFFFFC, 0x49FFFFFD}, {kRel24, 0x48000000, kHere - 0x2000000, 0x4A000000},
        {kRel14, 0x41820000, kHere + 0x7FFC, 0x41827FFC}, {kRel14Taken, 0x41A20001, kHere - 0x8000, 0x41A28001}, {kRel14NotTaken, 0x4182FFFC, kHere + 8, 0x41820008},
        {kAddr24, 0x48000002, 0x01FFFFFC, 0x49FFFFFE}, {kAddr24, 0x48000003, 0xFE000000, 0x4A000003}, {kAddr14, 0x41820002, 0x1000, 0x41821002},
        {kAddr14Taken, 0x41A20002, 0xFFFF8000, 0x41A28002}, {kAddr14NotTaken, 0x41820002, 4, 0x41820006},
    };
    for (const auto& b : all) {
        bool done = false;
        CHECK_EQ(write(b.type, b.word, kHere, b.target, &done), b.result);
        CHECK(done);
    }
    // Too far, or not on an instruction: nothing is written.
    const struct { RelType type; uint32_t target; } refused[] = {
        {kRel24, kHere + 0x2000000}, {kRel24, kHere - 0x2000004}, {kRel24, kHere + 2}, {kRel14, kHere + 0x8000}, {kRel14Taken, kHere - 0x8004}, {kRel14NotTaken, kHere + 1},
        {kAddr24, 0x80003100}, {kAddr14, 0x8000}, {kAddr14Taken, 0xFFFF7FFC}, {kAddr14NotTaken, 6},
    };
    for (const auto& b : refused) {
        bool done = true;
        CHECK_EQ(write(b.type, 0x48000001, kHere, b.target, &done), 0x48000001u);
        CHECK(!done);
    }
}

// Calls the program and itself, reads its data and its .bss, and has a table with functions of both.
RelFile module() {
    RelFile f;
    f.id = kId;
    Bytes text = words({0x3C600000, 0x80630000, 0x48000001, 0x48000001, 0x41820000, 0x3C800000, 0x38840000, kBlr, 0x38600001, kBlr});
    f.add(std::move(text), true);
    f.add(words({0, 0x11, 0, 0, 0}), false);
    f.add_bss(0x20);
    f.prolog_section = f.epilog_section = f.unresolved_section = kText;
    f.epilog = 0x1C;
    f.unresolved = 0x20;
    f.relocate(0, kText, 0x08, kRel24, 0, 0x80003100);
    f.relocate(0, kData, 0x00, kAddr32, 0, 0x80003200);
    f.relocate(kId, kText, 0x02, kAddr16Ha, kData, 4);
    f.relocate(kId, kText, 0x06, kAddr16Lo, kData, 4);
    f.relocate(kId, kText, 0x0C, kRel24, kText, 0x20);
    f.relocate(kId, kText, 0x10, kRel14, kText, 0x1C);
    f.relocate(kId, kText, 0x16, kAddr16Ha, kBss, 0x10);
    f.relocate(kId, kText, 0x1A, kAddr16Lo, kBss, 0x10);
    f.relocate(kId, kData, 0x08, kAddr32, kText, 0x20);
    f.relocate(kId, kData, 0x0C, kAddr32, kBss, 0x08);
    f.relocate(6, kData, 0x10, kAddr32, 1, 0x40);
    return f;
}

struct Linked { Bytes text, data; };
Linked link(const Bytes& file, uint32_t text, uint32_t data, uint32_t bss) {
    Rel r;
    std::vector<RelRelocation> all;
    CHECK(parse_rel(file, r, nullptr) && relocations(file, r, all, nullptr));
    const auto section = [&](uint32_t n) { return Bytes(file.begin() + r.sections[n].offset, file.begin() + r.sections[n].offset + r.sections[n].size); };
    Linked l{section(kText), section(kData)};
    const uint32_t bases[] = {0, text, data, bss};
    for (const RelRelocation& a : all) {
        if (a.target_module != 0 && a.target_module != kId) continue;           // that one is not there yet
        const uint32_t target = a.target_module == 0 ? a.addend : bases[a.target_section] + a.addend;
        CHECK(relocate(a.type, (a.section == kText ? l.text : l.data).data() + a.offset, bases[a.section] + a.offset, target));
    }
    return l;
}

TEST_CASE(two_places) {
    const Bytes file = module().write();
    const Linked low = link(file, 0x80400000, 0x80408000, 0x80410000), high = link(file, 0x81230020, 0x8123FFE0, 0x81250000);
    CHECK(low.text == words({0x3C608041, 0x80638004, 0x4BC030F9, 0x48000015, 0x4182000C, 0x3C808041, 0x38840010, kBlr, 0x38600001, kBlr}));
    CHECK(low.data == words({0x80003200, 0x11, 0x80400020, 0x80410008, 0}));
    CHECK(high.text == words({0x3C608124, 0x8063FFE4, 0x4ADD30D9, 0x48000015, 0x4182000C, 0x3C808125, 0x38840010, kBlr, 0x38600001, kBlr}));
    CHECK(high.data == words({0x80003200, 0x11, 0x81230040, 0x81250008, 0}));
}

bool has(const ppc::Program& p, uint32_t type, uint32_t section, uint32_t at, uint32_t target_section, uint32_t target) {
    return std::any_of(p.targets.begin(), p.targets.end(), [&](const ppc::Target& t) {
        return t.type == type && t.section == section && t.at == at && t.target_section == target_section && t.target == target;
    });
}
bool points(const ppc::Program& p, uint32_t section, uint32_t at, uint32_t target_section, uint32_t target) {
    return std::any_of(p.pointers.begin(), p.pointers.end(), [&](const ppc::CodePointer& c) { return c.section == section && c.at == at && c.target_section == target_section && c.target == target; });
}

TEST_CASE(program) {
    RelFile f = module();
    f.relocate(kId, kData, 0x10, kAddr16Lo, kData, 0x15);           // one behind the last byte and one more: only the linker of the game can say where that is
    f.relocate(kId, kData, 0x12, kAddr16Lo, kData, 0x14);
    const Bytes file = f.write();
    Rel r;
    CHECK(parse_rel(file, r, nullptr));
    const std::vector<Symbol> symbols = {
        {0x1C, 4, "epilog's own name", "", true, ".text"}, {0x20, 8, "one", "", true, ".text"}, {0x00, 0x20, "prolog's own name", "", true, ".text"}, {0x04, 4, "data", "", false, ".data"},
    };
    ppc::Program p = make_program(file, r, ppc::Cpu::Broadway, symbols, "stage-1");
    CHECK_STR(p.name.c_str(), "stage_1");
    CHECK(p.relocatable && p.cpu == ppc::Cpu::Broadway && p.entry == 0);
    CHECK_EQ(p.sections.size(), size_t(4));
    if (p.sections.size() != 4) return;
    CHECK(p.sections[0].size == 0 && p.sections[0].bytes.empty());
    CHECK(p.sections[kText].execute && !p.sections[kText].write && p.sections[kText].address == 0 && p.sections[kText].size == 40 && p.sections[kText].bytes.size() == 40);
    CHECK(!p.sections[kData].execute && p.sections[kData].write && p.sections[kData].bytes.size() == 20);
    CHECK(p.sections[kBss].size == 0x20 && p.sections[kBss].bytes.empty() && p.sections[kBss].write);

    CHECK_EQ(p.targets.size() + p.pointers.size(), size_t(13));
    CHECK(has(p, kRel24, kText, 0x08, ppc::kPpcAbsolute, 0x80003100) && has(p, kRel24, kText, 0x0C, kText, 0x20) && has(p, kRel14, kText, 0x10, kText, 0x1C));
    CHECK(has(p, kAddr16Ha, kText, 0x02, kData, 4) && has(p, kAddr16Lo, kText, 0x06, kData, 4) && has(p, kAddr16Lo, kText, 0x1A, kBss, 0x10));
    CHECK(has(p, kAddr32, kData, 0x0C, kBss, 8) && has(p, kAddr32, kData, 0x10, ppc::kPpcLinked, 0x40));
    CHECK(has(p, kAddr16Lo, kData, 0x10, ppc::kPpcLinked, 0x15) && has(p, kAddr16Lo, kData, 0x12, kData, 0x14));
    CHECK_EQ(p.pointers.size(), size_t(2));
    CHECK(points(p, kData, 0x00, ppc::kPpcAbsolute, 0x80003200) && points(p, kData, 0x08, kText, 0x20));

    CHECK_EQ(p.functions.size(), size_t(3));
    if (p.functions.size() == 3) {
        const struct { uint32_t at, size; const char* name; } expected[] = {{0x00, 0x20, "_prolog"}, {0x1C, 4, "_epilog"}, {0x20, 8, "_unresolved"}};
        for (size_t n = 0; n < 3; ++n) {
            CHECK(p.functions[n].section == kText && p.functions[n].address == expected[n].at && p.functions[n].size == expected[n].size);
            CHECK_STR(p.functions[n].name.c_str(), expected[n].name);
        }
    }

    const std::filesystem::path folder = std::filesystem::temp_directory_path() / "nue_dol_loader_module";
    ppc::Program q;
    std::string error;
    CHECK(ppc::save(p, folder, &error) && ppc::load(folder, q, &error));
    CHECK_STR(error.c_str(), "");
    CHECK(q.relocatable && q.targets.size() == p.targets.size() && q.pointers.size() == p.pointers.size() && q.functions.size() == p.functions.size());
    CHECK(has(q, kAddr32, kData, 0x10, ppc::kPpcLinked, 0x40) && points(q, kData, 0x00, ppc::kPpcAbsolute, 0x80003200));
    std::error_code ignored;
    std::filesystem::remove_all(folder, ignored);

    // Relocations that end nowhere, and another file.
    CHECK(make_program(std::span(file).first(file.size() - 8), r, ppc::Cpu::Gekko, {}, "x").sections.empty());
}

// Two sections of code: the names of a map, and the numbers of the recompiler, say which one is meant.
TEST_CASE(sections_of_symbols) {
    RelFile f;
    f.add(words({kBlr, kBlr}), true);
    f.add(words({1}), false);
    f.add(words({kBlr, kBlr, kBlr}), true);
    const Bytes file = f.write();
    Rel r;
    CHECK(parse_rel(file, r, nullptr));
    const auto places = [&](std::vector<Symbol> symbols) {
        std::vector<std::pair<uint32_t, uint32_t>> all;
        for (const ppc::FunctionSeed& s : make_program(file, r, ppc::Cpu::Gekko, symbols, "x").functions) all.emplace_back(s.section, s.address);
        return all;
    };
    using Places = std::vector<std::pair<uint32_t, uint32_t>>;
    CHECK(places({{0, 8, "init", "", true, ".init"}, {4, 4, "a", "", true, ".text"}, {8, 4, "b", "", true, ".text"}}) == (Places{{1, 0}, {3, 4}, {3, 8}}));
    CHECK(places({{0x04000008, 4, "a", "", true, ""}, {0x02000004, 4, "b", "", true, ""}, {0x03000000, 4, "data", "", true, ""}, {0x10000000, 4, "nowhere", "", true, ""}}) == (Places{{1, 4}, {3, 8}}));
    CHECK(places({{4, 4, "which", "", true, ""}}).empty());          // of which section, nobody says
}

// Functions of the program that only a module calls.
TEST_CASE(references) {
    DolFile d;
    d.text.push_back({0x80003100, Bytes()});
    for (int n = 0; n < 0x60; ++n) add32(d.text[0].bytes, kBlr);
    d.data.push_back({0x80004000, words({0})});
    d.entry = 0x80003100;
    const Bytes game_file = d.write();
    Dol dol;
    CHECK(parse_dol(game_file, dol, nullptr));
    const Symbol known[] = {{0x80003100, 4, "start", "", true, ""}};
    ppc::Program game = make_program(game_file, dol, ppc::Cpu::Gekko, known, "game");
    RelFile f = module();                                           // calls 0x80003100, has the address of 0x80003200
    f.relocate(0, kData, 0x04, kAddr32, 0, 0x80004000);
    f.relocate(0, kData, 0x0C, kAddr32, 0, 0x80003240);
    f.relocate(0, kData, 0x10, kAddr32, 0, 0x80003240);
    const Bytes file = f.write();
    Rel r;
    CHECK(parse_rel(file, r, nullptr));
    CHECK_EQ(add_references(game, file, r), size_t(2));
    CHECK_EQ(add_references(game, file, r), size_t(0));
    CHECK_EQ(game.functions.size(), size_t(3));
    if (game.functions.size() == 3) CHECK(game.functions[0].name == "start" && game.functions[1].address == 0x80003200 && game.functions[2].address == 0x80003240);
    ppc::Program itself = make_program(file, r, ppc::Cpu::Gekko, {}, "x");
    CHECK_EQ(add_references(itself, file, r), size_t(0));
}
}  // namespace

TEST_MAIN_BEGIN
RUN(words_and_halves);
RUN(branches);
RUN(two_places);
RUN(program);
RUN(sections_of_symbols);
RUN(references);
TEST_MAIN_END
