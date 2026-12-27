// Puts the module at two places in turn and links it there, as the game would.
#include "game.h"
#include "rel.h"

#include "flow/machine.hpp"
#include "nue_test.h"

using namespace nue::legacy::ppc;
using namespace nue::legacy::ppc::test;

namespace {
Machine* g_machine;
Program g_rel;

uint32_t offset_of(const char* name) {
    for (const FunctionSeed& f : g_rel.functions) if (f.name == name) return f.address;
    return 0xFFFFFFFF;
}

// OSLink: the sections one after the other, the relocations in memory, and then what the bridge does: the bases, and the functions into the table.
void link(uint32_t place, uint32_t far_function, uint32_t far_data) {
    Machine& m = *g_machine;
    uint32_t bases[8] = {};
    CHECK_EQ(rel_module.section_count, uint32_t(g_rel.sections.size()));
    for (size_t n = 0; n < g_rel.sections.size(); ++n) {
        const Section& s = g_rel.sections[n];
        if (!s.size) continue;
        bases[n] = place;
        std::memset(m.base + place, 0, s.size);
        if (!s.bytes.empty()) std::memcpy(m.base + place, s.bytes.data(), s.bytes.size());
        place += (s.size + 31) & ~31u;
    }
    for (const Target& t : g_rel.targets) {
        const uint32_t to = t.target_section == kPpcLinked ? (t.target == 1 ? far_function : far_data) : t.target_section == kPpcAbsolute ? t.target : bases[t.target_section] + t.target;
        const uint32_t at = bases[t.section] + (t.at & ~3u);
        uint8_t* const word = m.base + at;
        switch (t.type) {
            case 4: to_be<uint16_t>(word + 2, uint16_t(to)); break;
            case 5: to_be<uint16_t>(word + 2, uint16_t(to >> 16)); break;
            case 6: to_be<uint16_t>(word + 2, uint16_t((to + 0x8000) >> 16)); break;
            case 10: to_be<uint32_t>(word, from_be<uint32_t>(word) | ((to - at) & 0x03FFFFFC)); break;
            case 11: break;                                                     // out of its reach here; nothing reads the word
            default: CHECK(false);
        }
    }
    for (const CodePointer& c : g_rel.pointers) to_be<uint32_t>(m.base + bases[c.section] + c.at, bases[c.target_section] + c.target);
    for (size_t n = 0; n < g_rel.sections.size(); ++n) rel_module.section_bases[n] = bases[n];
    ppc_add_module(m.table, rel_module);
}

void use(uint32_t text, uint32_t far_sum) {
    Machine& m = *g_machine;
    const auto at = [&](const char* name) { return text + offset_of(name); };
    CHECK_EQ(m.run(at("jumper")), 7u);
    CHECK_EQ(m.run(at("prolog"), 5), 5u + 33 + 1000 + 22);
    CHECK_EQ(m.run(at("where")), at("where") + 8);                              // LR holds the address of the running game
    CHECK_EQ(m.run(at("own_pointer")), at("prolog"));
    CHECK_EQ(m.run("call_it", m.run(at("own_pointer")), 6), 6u + 33 + 1000 + 22);
    CHECK_EQ(m.run(at("by_pointer"), 1), 1001u);
    CHECK_EQ(m.run(at("add_if"), 3, 4), 7u);
    CHECK_EQ(m.run(at("add_if"), 3, 0), 0u);
    CHECK_EQ(m.run(at("linked"), 100, 20), far_sum);
    for (uint32_t k = 1; k <= 3; ++k) CHECK_EQ(m.run(at("counter")), k);
}

TEST_CASE(two_places) {
    Machine& m = *g_machine;
    constexpr uint32_t kFirst = 0x80400000, kSecond = 0x8051A340, kRoom = 0x10000;
    CHECK_EQ(m.memory->commit(kFirst, kRoom, nue::legacy::kPageReadWrite), NUE_OK);
    CHECK_EQ(m.memory->commit(kSecond & ~4095u, kRoom, nue::legacy::kPageReadWrite), NUE_OK);
    CHECK_EQ(rel_module.code_hash, code_hash(g_rel));
    const uint32_t add = m.at("game_add");
    link(kFirst, add, 0x12348000);
    use(kFirst, 120 + 0x12348000);
    CHECK(m.table.find(kFirst) != m.table.miss());
    ppc_remove_module(m.table, rel_module);
    CHECK(m.table.find(kFirst) == m.table.miss() && m.table.find(kFirst + offset_of("prolog")) == m.table.miss());
    std::memset(m.base + kFirst, 0xFF, kRoom);

    // Elsewhere, with another function and other data in the module that it leans on.
    m.host(0x80700000, [](PPCContext& c, uint8_t*) { c.r3.u64 = c.r3.u32 * c.r4.u32; });
    link(kSecond, 0x80700000, 0x00017FFF);
    use(kSecond, 2000 + 0x00017FFF);
    ppc_remove_module(m.table, rel_module);
}
}  // namespace

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc != 2) return 2;
    Machine machine;
    g_machine = &machine;
    std::string error;
    CHECK(machine.open(std::filesystem::path(argv[1]) / "game", game_module));
    CHECK(load(std::filesystem::path(argv[1]) / "rel", g_rel, &error));
    if (nue_test::failures()) return 1;
    RUN(two_places);
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
