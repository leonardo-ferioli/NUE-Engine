// A DOL that the test writes, field by field: what is read from it, what a damaged one gives, and the program the recompiler gets.
#include "nue_legacy/ppc/big_endian.hpp"
#include "nue_test.h"
#include "writers.hpp"

#include <cstddef>
#include <filesystem>
#include <span>
#include <system_error>

using namespace nue::legacy;
using namespace nue::legacy::dol;
using namespace nue::legacy::dol::test;

namespace {
constexpr uint32_t kEntry = 0x80003100, kRegisters = 0x80005620, kMain = 0x80005640;

// Sections that are not in the order of their addresses, .bss over small data as CodeWarrior's linker leaves it, and a start that is made as the library's is.
DolFile game() {
    DolFile d;
    d.text.push_back({0x80005600, Bytes()});
    for (int n = 0; n < 8; ++n) add32(d.text[0].bytes, kBlr);
    for (const uint32_t w : {lis(1, 0x8000), ori(1, 1, 0x9000), lis(2, 0x8001), ori(2, 2, 0x8000), lis(13, 0x8000), ori(13, 13, 0xF120), kBlr, kNopWord}) add32(d.text[0].bytes, w);
    for (const uint32_t w : {li(3, 7), kBlr}) add32(d.text[0].bytes, w);
    d.text.push_back({kEntry, words({bl(kEntry, kRegisters), bl(kEntry + 4, kMain), 0x48000000})});
    d.data.push_back({0x80006000, words({1, 2, 3, 4})});
    d.data.push_back({0x80007100, words({5, 6})});                  // .sdata, inside the range of .bss
    d.data.push_back({0x80007200, words({7})});                     // .sdata2, too
    d.bss_address = 0x80007000;
    d.bss_size = 0x300;
    d.entry = kEntry;
    return d;
}
bool parses(const Bytes& file, std::string* error = nullptr) {
    Dol d;
    return parse_dol(file, d, error);
}
const ppc::Section* section(const ppc::Program& p, const char* name) {
    for (const ppc::Section& s : p.sections) if (s.name == name) return &s;
    return nullptr;
}

TEST_CASE(what_is_in_it) {
    const Bytes file = game().write();
    Dol d;
    std::string error = "none";
    CHECK(parse_dol(file, d, &error));
    CHECK_STR(error.c_str(), "none");
    CHECK_EQ(d.sections.size(), size_t(5));
    if (d.sections.size() != 5) return;
    CHECK(d.sections[0].text && d.sections[1].text && !d.sections[2].text && !d.sections[4].text);
    CHECK_EQ(d.sections[0].address, 0x80005600u);
    CHECK_EQ(d.sections[0].offset, 0x100u);
    CHECK_EQ(d.sections[0].size, 18u * 4);
    CHECK_EQ(d.sections[1].address, kEntry);
    CHECK_EQ(d.sections[4].address, 0x80007200u);
    CHECK_EQ(d.sections[4].size, 4u);
    CHECK_EQ(get32(file, d.sections[4].offset), 7u);
    CHECK_EQ(d.bss_address, 0x80007000u);
    CHECK_EQ(d.bss_size, 0x300u);
    CHECK_EQ(d.entry, kEntry);
}

TEST_CASE(damaged) {
    const Bytes good = game().write();
    struct Damage { const char* what; size_t at; uint32_t value; };
    constexpr size_t kOffset = 0x00, kAddress = 0x48, kSize = 0x90;
    const Damage all[] = {
        {"a section before the end of the header", kOffset, 0xE0}, {"a section behind the end of the file", kOffset + 7 * 4, uint32_t(good.size())},
        {"an offset that wraps", kOffset + 4, 0xFFFFFFF0}, {"a section longer than the file", kSize + 7 * 4, uint32_t(good.size())}, {"a size that wraps", kSize, 0xFFFFFFFF},
        {"an address that wraps", kAddress + 7 * 4, 0xFFFFFFF8}, {"code on an odd address", kAddress, 0x80005602}, {"two sections at one place", kAddress + 8 * 4, 0x8000600C},
        {"a section over the end of another", kAddress + 7 * 4, 0x80005644}, {".bss that wraps", 0xDC, 0x90000000}, {"a start in data", 0xE0, 0x80006000},
        {"a start outside", 0xE0, 0x80003000}, {"a start behind the end of its section", 0xE0, kEntry + 12}, {"a start between instructions", 0xE0, kEntry + 2}, {"no start", 0xE0, 0},
    };
    for (const Damage& d : all) {
        Bytes bad = good;
        put32(bad, d.at, d.value);
        std::string error;
        if (parses(bad, &error) || error.empty()) std::printf("  %s: %s\n", d.what, error.c_str());
        CHECK(!parses(bad, &error) && error.starts_with("DOL: "));
    }
    // Cut anywhere before the end of the last section.
    const size_t end = get32(good, 0x00 + 9 * 4) + 4;
    for (size_t n = 0; n < end; ++n) CHECK(!parses(Bytes(good.begin(), good.begin() + std::ptrdiff_t(n))));
    CHECK(parses(Bytes(good.begin(), good.begin() + std::ptrdiff_t(end))));
    CHECK(!parses(Bytes(0x100)));                                   // no section at all
}

TEST_CASE(program) {
    const Bytes file = game().write();
    Dol d;
    CHECK(parse_dol(file, d, nullptr));
    const std::vector<Symbol> symbols = {
        {kMain, 8, "main", "game.o", true, ".text"}, {kRegisters, 0x7000, "__init_registers", "", true, ""}, {kMain, 4, "again", "", true, ""}, {0x80006000, 16, "table", "", false, ""},
        {0x80006004, 4, "code in data", "", true, ""}, {kMain + 2, 4, "odd", "", true, ""}, {0x80005800, 4, "outside", "", true, ""},
    };
    const ppc::Program p = make_program(file, d, ppc::Cpu::Gekko, symbols, "3D game.dol");
    CHECK_STR(p.name.c_str(), "m3D_game_dol");
    CHECK(p.cpu == ppc::Cpu::Gekko && !p.relocatable);
    CHECK_EQ(p.entry, kEntry);
    CHECK_EQ(p.r2, 0x80018000u);
    CHECK_EQ(p.r13, 0x8000F120u);

    const ppc::Section* const text = section(p, ".text1");
    CHECK(text && text->address == kEntry && text->execute && !text->write && text->size == 12 && text->bytes.size() == 12);
    const ppc::Section* const data = section(p, ".data0");
    CHECK(data && data->address == 0x80006000 && !data->execute && data->write && data->bytes == words({1, 2, 3, 4}));
    // .bss is what lies between the small data.
    const struct { const char* name; uint32_t address, size; } gaps[] = {{".bss0", 0x80007000, 0x100}, {".bss1", 0x80007108, 0xF8}, {".bss2", 0x80007204, 0xFC}};
    for (const auto& g : gaps) {
        const ppc::Section* const s = section(p, g.name);
        CHECK(s && s->address == g.address && s->size == g.size && s->write && !s->execute && s->bytes.empty());
    }
    CHECK_EQ(p.sections.size(), size_t(8));
    CHECK_EQ(ppc::from_be<uint32_t>(p.bytes(0x80007104, 4).data()), 6u);

    CHECK_EQ(p.functions.size(), size_t(2));                        // the others are data, or no place where an instruction is
    if (p.functions.size() == 2) {
        CHECK(p.functions[0].address == kRegisters && p.functions[0].size == 0 && p.functions[0].name == "__init_registers");       // its size leaves the section: not known
        CHECK(p.functions[1].address == kMain && p.functions[1].size == 8 && p.functions[1].name == "main" && p.functions[1].section == ppc::kPpcAbsolute);
    }

    // What the tool writes, nue_ppc_recomp reads.
    const std::filesystem::path folder = std::filesystem::temp_directory_path() / "nue_dol_loader_program";
    std::string error;
    ppc::Program q;
    CHECK(ppc::save(p, folder, &error) && ppc::load(folder, q, &error));
    CHECK_STR(error.c_str(), "");
    CHECK(q.name == p.name && q.entry == p.entry && q.r2 == p.r2 && q.r13 == p.r13 && q.sections.size() == p.sections.size() && q.functions.size() == 2);
    CHECK_EQ(ppc::code_hash(q), ppc::code_hash(p));
    std::error_code ignored;
    std::filesystem::remove_all(folder, ignored);

    // Another file than the one that was parsed.
    CHECK(make_program(std::span(file).first(0x110), d, ppc::Cpu::Gekko, {}, "game").sections.empty());
}

// The start of a program in one section, and r2 and r13 of it.
ppc::Program started(std::initializer_list<uint32_t> code, std::span<const Symbol> symbols = {}) {
    DolFile f;
    f.text.push_back({kEntry, words(code)});
    f.entry = kEntry;
    const Bytes file = f.write();
    Dol d;
    CHECK(parse_dol(file, d, nullptr));
    return make_program(file, d, ppc::Cpu::Broadway, symbols, "");
}

TEST_CASE(small_data) {
    // In the start itself, with addi, whose lower half is signed.
    ppc::Program p = started({lis(2, 0x8001), addi(2, 2, 0x8000), lis(13, 0x8002), addi(13, 13, 0x10), kBlr});
    CHECK_EQ(p.r2, 0x80008000u);
    CHECK_EQ(p.r13, 0x80020010u);
    CHECK_STR(p.name.c_str(), "game");
    // Registers that are cleared first, halves that go through another register, and calls of calls: 0 is a jump over data, 2 the function.
    p = started({0x48000008, 0xFFFFFFFF, bl(8, 20), 0x48000000, 0, li(2, 0), li(13, 0), bl(28, 40), kBlr, 0, lis(5, 0x8123), ori(2, 5, 0xFFF0), lis(13, 0x8234), ori(13, 13, 0), kBlr});
    CHECK_EQ(p.r2, 0x8123FFF0u);
    CHECK_EQ(p.r13, 0x82340000u);
    // Later code uses r2 for something else: the search ends with the function that made both.
    p = started({bl(0, 16), lis(2, 0x1111), ori(2, 2, 0x1111), kBlr, lis(2, 0x8001), ori(2, 2, 4), lis(13, 0x8001), ori(13, 13, 8), kBlr});
    CHECK_EQ(p.r2, 0x80010004u);
    CHECK_EQ(p.r13, 0x80010008u);
    // Only one of them, or from something the search does not know: neither.
    CHECK_EQ(started({lis(2, 0x8001), ori(2, 2, 4), kBlr}).r2, 0u);
    CHECK_EQ(started({lis(2, 0x8001), ori(2, 2, 4), ori(13, 4, 8), kBlr}).r13, 0u);
    CHECK_EQ(started({0x48000000}).r2, 0u);                         // a jump to itself
    const Symbol names[] = {{0x80010000, 0, "_SDA_BASE_", "", false, ""}, {0x80020000, 0, "_SDA2_BASE_", "", false, ""}};
    p = started({kBlr}, names);
    CHECK_EQ(p.r13, 0x80010000u);
    CHECK_EQ(p.r2, 0x80020000u);
}
}  // namespace

TEST_MAIN_BEGIN
RUN(what_is_in_it);
RUN(damaged);
RUN(program);
RUN(small_data);
TEST_MAIN_END
