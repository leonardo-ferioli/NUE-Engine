// The way of a console's tool: a game's .dol and one of its .rel files, with lists of their functions, become the programs that the recompiler gets. The files stay next to
// them, for the test loads the module from its file, as the game does.
#include "guest_asm.hpp"
#include "nue_legacy/dol/loader/executables.hpp"
#include "writers.hpp"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>

using namespace nue::legacy;
using namespace nue::legacy::ppc::test;
using ppc::Cpu;
using dol::test::DolFile;
using dol::test::RelFile;
using dol::test::words;

namespace {
constexpr uint32_t kText = 1, kData = 2, kBss = 3, kGame = 0, kOwn = 2, kOther = 7;

std::string list_of(const Code& code, const char* leave_out = "") {
    std::string s;
    char line[128];
    for (const ppc::FunctionSeed& f : code.functions()) {
        if (f.name == leave_out) continue;
        std::snprintf(line, sizeof line, "%08X %X %s\n", f.address, f.size, f.name.c_str());
        s += line;
    }
    return s;
}
bool write(const std::filesystem::path& to, const std::vector<uint8_t>& bytes) {
    std::ofstream file(to, std::ios::binary);
    file.write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
    return bool(file);
}
}  // namespace

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    const std::filesystem::path folder = argv[1];

    // The program. Its start sets the small data up as the library does; `by_module` is not in the list of its functions, and nothing in the program calls it.
    Code g(Cpu::Gekko, 0x80003100);
    g.function("__start", {mflr(12), bl("__init_registers"), mtlr(12), i(Op::lwz, 3, -0x7FF0, 13), blr()});
    g.function("__init_registers", {lis(2, 0x8000), i(Op::ori, 2, 2, 0x7000), lis(13, 0x8001), i(Op::ori, 13, 13, 0xC000), blr()});
    g.function("game_add", {i(Op::add, 3, 3, 4), blr()});
    g.function("by_module", {i(Op::mulli, 3, 3, 3), blr()});
    DolFile game_file;
    game_file.text.push_back({0x80003100, g.bytes()});
    game_file.data.push_back({0x80014010, words({0x600D, 0})});             // r13 - 0x7FF0
    game_file.bss_address = 0x80014000;
    game_file.bss_size = 0x100;
    game_file.entry = 0x80003100;
    const std::vector<uint8_t> dol_bytes = game_file.write();

    // The module.
    Code m(Cpu::Gekko, 0);
    RelFile rel;
    rel.id = kOwn;
    struct Relocation { uint32_t module, section, at, type, target_section, addend; };
    std::vector<Relocation> relocations;
    const auto to = [&](uint32_t module, uint32_t at, uint32_t type, uint32_t section, uint32_t addend) { relocations.push_back({module, kText, at, type, section, addend}); };
    const Word external = raw(0x48000001);
    // u32 prolog(a): by_module(game_add(a, data[1]))
    m.function("_prolog", {mflr(0), i(Op::stwu, 1, -16, 1), i(Op::stw, 0, 20, 1), lis(4, 0), i(Op::lwz, 4, 0, 4), external, external, i(Op::lwz, 0, 20, 1), mtlr(0), i(Op::addi, 1, 1, 16), blr()});
    to(kOwn, 3 * 4 + 2, dol::kAddr16Ha, kData, 4);
    to(kOwn, 4 * 4 + 2, dol::kAddr16Lo, kData, 4);
    to(kGame, 5 * 4, dol::kRel24, 0, g.address("game_add"));
    to(kGame, 6 * 4, dol::kRel24, 0, g.address("by_module"));
    // u32 counter(): how often it was called since the module was linked
    uint32_t at = m.here();
    m.function("counter", {lis(4, 0), i(Op::addi, 4, 4, 0), i(Op::lwz, 3, 0, 4), i(Op::addi, 3, 3, 1), i(Op::stw, 3, 0, 4), blr()});
    to(kOwn, at + 2, dol::kAddr16Ha, kBss, 8);
    to(kOwn, at + 6, dol::kAddr16Lo, kBss, 8);
    // u32 choose(n, a): the function n of a table, one of the program, one of its own and one of another module, called with (a, a)
    at = m.here();
    m.function("choose", {lis(5, 0), i(Op::addi, 5, 5, 0), mflr(12), i(Op::rlwinm, 3, 3, 2, 0, 29), i(Op::lwzx, 6, 5, 3), mtctr(6), mr(3, 4), bctrl(), mtlr(12), blr()});
    to(kOwn, at + 2, dol::kAddr16Ha, kData, 8);
    to(kOwn, at + 6, dol::kAddr16Lo, kData, 8);
    m.function("negative", {i(Op::neg, 3, 3), blr()});
    // u32 other(a): a function of another module
    at = m.here();
    m.function("other", {mflr(12), external, mtlr(12), blr()});
    to(kOther, at + 4, dol::kRel24, 1, 0x40);
    rel.add(m.bytes(), true);
    rel.add(words({1, 100, 0, 0, 0}), false);
    rel.add_bss(16);
    relocations.push_back({kGame, kData, 8, dol::kAddr32, 0, g.address("game_add")});
    relocations.push_back({kOwn, kData, 12, dol::kAddr32, kText, m.address("negative")});
    relocations.push_back({kOther, kData, 16, dol::kAddr32, 1, 0x40});
    for (const Relocation& r : relocations) rel.relocate(r.module, r.section, r.at, r.type, r.target_section, r.addend);
    rel.prolog_section = rel.epilog_section = kText;
    rel.epilog = m.address("counter");
    const std::vector<uint8_t> rel_bytes = rel.write();

    dol::Dol d;
    dol::Rel r;
    std::vector<dol::Symbol> of_game, of_module;
    std::string error;
    const auto failed = [&] { return std::fprintf(stderr, "%s\n", error.c_str()), 1; };
    if (!dol::parse_dol(dol_bytes, d, &error) || !dol::parse_rel(rel_bytes, r, &error)) return failed();
    if (!dol::parse_symbols(list_of(g, "by_module"), of_game, &error) || !dol::parse_symbols(list_of(m), of_module, &error)) return failed();
    ppc::Program game = dol::make_program(dol_bytes, d, Cpu::Gekko, of_game, "game");
    if (dol::add_references(game, rel_bytes, r) != 1) return std::fprintf(stderr, "the module calls one function that the game's list does not have\n"), 1;
    const ppc::Program module = dol::make_program(rel_bytes, r, Cpu::Gekko, of_module, "rel");
    if (!ppc::save(game, folder / "game", &error) || !ppc::save(module, folder / "rel", &error)) return failed();
    if (!write(folder / "game.dol", dol_bytes) || !write(folder / "module.rel", rel_bytes)) return std::fprintf(stderr, "the files cannot be written\n"), 1;
    return 0;
}
