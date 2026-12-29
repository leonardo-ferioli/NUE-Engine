// The way of the running game: the program is placed, the module is read from its file, put at two places in turn and linked there with relocate(), as OSLink does, and
// the recompiled code of both runs.
#include "game.h"
#include "rel.h"

#include "flow/machine.hpp"
#include "nue_legacy/dol/loader/executables.hpp"
#include "nue_test.h"

#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>

using namespace nue::legacy;
using namespace nue::legacy::ppc::test;

namespace {
Machine* g_machine;
std::vector<uint8_t> g_file;
dol::Rel g_rel;
ppc::Program g_program;

uint32_t offset_of(const char* name) {
    for (const ppc::FunctionSeed& f : g_program.functions) if (f.name == name) return f.address;
    std::printf("  the module has no function %s\n", name);
    return 0;
}

// The file goes to `place` as it is, with .bss behind it; `other` is where section 1 of module 7 lies.
void link(uint32_t place, uint32_t other) {
    Machine& m = *g_machine;
    std::memcpy(m.base + place, g_file.data(), g_file.size());
    const uint32_t bss = (place + uint32_t(g_file.size()) + 31) & ~31u;
    std::memset(m.base + bss, 0, g_rel.bss_size);
    uint32_t bases[8] = {};
    for (size_t n = 0; n < g_rel.sections.size() && n < 8; ++n)
        if (const dol::RelSection& s = g_rel.sections[n]; s.size) bases[n] = s.offset ? place + s.offset : bss;
    std::vector<dol::RelRelocation> all;
    CHECK(dol::relocations(g_file, g_rel, all, nullptr));
    CHECK_EQ(all.size(), g_program.targets.size() + g_program.pointers.size());
    for (const dol::RelRelocation& r : all) {
        const uint32_t target = r.target_module == 0 ? r.addend : r.target_module == g_rel.id ? bases[r.target_section] + r.addend : other + r.addend;
        const uint32_t at = bases[r.section] + r.offset;
        CHECK(dol::relocate(r.type, m.base + at, at, target));
    }
    CHECK_EQ(rel_module.section_count, uint32_t(g_rel.sections.size()));
    for (size_t n = 0; n < g_rel.sections.size() && n < 8; ++n) rel_module.section_bases[n] = bases[n];
    ppc::ppc_add_module(m.table, rel_module);
}

TEST_CASE(program) {
    Machine& m = *g_machine;
    CHECK(m.program.entry == 0x80003100 && m.program.r2 == 0x80007000 && m.program.r13 == 0x8001C000);
    CHECK_EQ(m.run(m.program.entry), 0x600Du);                      // the word at -0x7FF0(r13)
}

TEST_CASE(two_places) {
    Machine& m = *g_machine;
    constexpr uint32_t kRoom = 0x4000;
    CHECK_EQ(m.memory->commit(0x80500000, 0x100000, kPageReadWrite), NUE_OK);
    CHECK_EQ(rel_module.code_hash, ppc::code_hash(g_program));
    m.host(0x80600040, [](ppc::PPCContext& c, uint8_t*) { c.r3.u64 = c.r3.u32 + 1000; });
    m.host(0x805F0040, [](ppc::PPCContext& c, uint8_t*) { c.r3.u64 = c.r3.u32 + 2000; });
    const struct { uint32_t place, other, result; } places[] = {{0x80500000, 0x80600000, 1000}, {0x8054A3C0, 0x805F0000, 2000}};
    for (const auto& p : places) {
        link(p.place, p.other);
        const uint32_t text = p.place + g_rel.sections[1].offset;
        CHECK_EQ(g_rel.prolog.offset, offset_of("_prolog"));
        CHECK_EQ(m.run(text + g_rel.prolog.offset, 5), (5u + 100) * 3);
        for (uint32_t k = 1; k <= 3; ++k) CHECK_EQ(m.run(text + offset_of("_epilog")), k);      // the list calls it counter; the header's name wins
        CHECK_EQ(m.run(text + offset_of("choose"), 0, 21), 42u);
        CHECK_EQ(m.run(text + offset_of("choose"), 1, 21), uint32_t(-21));
        CHECK_EQ(m.run(text + offset_of("choose"), 2, 21), 21 + p.result);
        CHECK_EQ(m.run(text + offset_of("other"), 7), 7 + p.result);
        ppc::ppc_remove_module(m.table, rel_module);
        std::memset(m.base + p.place, 0xFF, kRoom);
    }
}
}  // namespace

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc != 2) return 2;
    const std::filesystem::path folder = argv[1];
    Machine machine;
    g_machine = &machine;
    std::string error;
    CHECK(machine.open(folder / "game", game_module));
    CHECK(ppc::load(folder / "rel", g_program, &error));
    std::ifstream file(folder / "module.rel", std::ios::binary);
    g_file.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
    CHECK(dol::parse_rel(g_file, g_rel, &error));
    CHECK_STR(error.c_str(), "");
    if (nue_test::failures()) return 1;
    RUN(program);
    RUN(two_places);
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
