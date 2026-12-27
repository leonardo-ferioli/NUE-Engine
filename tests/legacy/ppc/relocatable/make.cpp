// A game and a module without addresses, as a GameCube game and one of its REL files: the module calls the game, itself, and reads its own data, all through
// relocations. The test links it, as the game's OSLink would.
#include "guest_asm.hpp"
#include "nue_legacy/ppc/program.hpp"

#include <cstdio>

using namespace nue::legacy::ppc;
using namespace nue::legacy::ppc::test;

namespace {
constexpr uint32_t kText = 1, kData = 2, kBss = 3, kMore = 4;
enum : uint32_t { kAddr32 = 1, kLo = 4, kHi = 5, kHa = 6, kRel24 = 10, kRel14 = 11 };
}  // namespace

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    const std::filesystem::path folder = argv[1];

    Code g(Cpu::Gekko, 0x80003100);
    g.function("game_add", {i(Op::add, 3, 3, 4), blr()});
    // u32 call_it(function, argument)
    g.function("call_it", {mflr(0), i(Op::stwu, 1, -16, 1), i(Op::stw, 0, 20, 1), mtctr(3), mr(3, 4), bctrl(), i(Op::lwz, 0, 20, 1), mtlr(0), i(Op::addi, 1, 1, 16), blr()});
    Program game = g.program(g.address("call_it"));
    game.name = "game";

    Code text(Cpu::Gekko, 0), more(Cpu::Gekko, 0);
    std::vector<Target> targets;
    const auto to = [&](uint32_t at, uint32_t type, uint32_t section, uint32_t offset) { targets.push_back({at, kText, offset, section, type}); };
    const Word external = raw(0x48000001);

    // u32 jumper(): makes the address of a label and goes there through LR: 7
    text.function("jumper", {mflr(12), i(Op::addis, 11, 0, 0), i(Op::addi, 11, 11, 0), mtlr(11), blr(), li(3, -1), blr(), li(3, 7), mtlr(12), blr()});
    to(1 * 4, kHa, kText, 7 * 4);
    to(2 * 4, kLo, kText, 7 * 4);
    // u32 prolog(a): game_add(a, data[2]) + 1000 by `other` in another section + data[1]
    uint32_t at = text.here();
    text.function("prolog", {mflr(0), i(Op::stwu, 1, -16, 1), i(Op::stw, 0, 20, 1), i(Op::addis, 4, 0, 0), i(Op::lwz, 4, 0, 4), external, external,
        i(Op::addis, 5, 0, 0), i(Op::ori, 5, 5, 0), i(Op::lwz, 5, 4, 5), i(Op::add, 3, 3, 5), i(Op::lwz, 0, 20, 1), mtlr(0), i(Op::addi, 1, 1, 16), blr()});
    to(at + 3 * 4 + 2, kHa, kData, 8);                                          // the halfword of the immediate, as a file has it
    to(at + 4 * 4 + 2, kLo, kData, 8);
    to(at + 5 * 4, kRel24, kPpcAbsolute, g.address("game_add"));
    to(at + 6 * 4, kRel24, kMore, 0);
    to(at + 7 * 4, kHi, kData, 0);                                              // or the instruction
    to(at + 8 * 4, kLo, kData, 0);
    // u32 counter(): how often it was called since the module was linked
    at = text.here();
    text.function("counter", {i(Op::addis, 4, 0, 0), i(Op::addi, 4, 4, 0), i(Op::lwz, 3, 0, 4), i(Op::addi, 3, 3, 1), i(Op::stw, 3, 0, 4), blr()});
    to(at, kHa, kBss, 4);
    to(at + 4, kLo, kBss, 4);
    // where it is, by bl .+4, and by an address it makes
    text.function("where", {mflr(12), bl_words(1), mflr(3), mtlr(12), blr()});
    at = text.here();
    text.function("own_pointer", {i(Op::addis, 3, 0, 0), i(Op::addi, 3, 3, 0), blr()});
    to(at, kHa, kText, text.address("prolog"));
    to(at + 4, kLo, kText, text.address("prolog"));
    // u32 by_pointer(a): other(a), through a word of its data
    at = text.here();
    text.function("by_pointer", {i(Op::addis, 4, 0, 0), i(Op::lwz, 4, 0, 4), mtctr(4), bctr()});
    to(at, kHa, kData, 12);
    to(at + 4, kLo, kData, 12);
    // u32 add_if(a, b): game_add(a, b) as a tail call when b is not 0
    at = text.here();
    text.function("add_if", {i(Op::cmpi, 0, 0, 4, 0), raw(0x40820000) /* bne game_add */, li(3, 0), blr()});
    to(at + 4, kRel14, kPpcAbsolute, g.address("game_add"));
    // u32 linked(a, b): calls a function, and uses an address, of another module: only the game's linker knows which
    at = text.here();
    text.function("linked", {mflr(12), external, i(Op::addis, 5, 0, 0), i(Op::addi, 5, 5, 0), i(Op::add, 3, 3, 5), mtlr(12), blr()});
    to(at + 1 * 4, kRel24, kPpcLinked, 1);
    to(at + 2 * 4, kHa, kPpcLinked, 2);
    to(at + 3 * 4, kLo, kPpcLinked, 2);
    more.function("other", {i(Op::addi, 3, 3, 1000), blr()});

    Program rel;
    rel.name = "rel";
    rel.cpu = Cpu::Gekko;
    rel.relocatable = true;
    const auto words = [](std::initializer_list<uint32_t> values) {
        std::vector<uint8_t> bytes;
        for (const uint32_t v : values) for (int s = 24; s >= 0; s -= 8) bytes.push_back(uint8_t(v >> s));
        return bytes;
    };
    const auto section = [&](const char* name, bool execute, bool write, std::vector<uint8_t> bytes, uint32_t size) { rel.sections.push_back({name, 0, size, execute, write, std::move(bytes)}); };
    section("", false, false, {}, 0);
    section(".text", true, false, text.bytes(), text.here());
    section(".data", false, true, words({11, 22, 33, 0}), 16);
    section(".bss", false, true, {}, 16);
    section(".more", true, false, more.bytes(), more.here());
    for (FunctionSeed f : text.functions()) { f.section = kText; rel.functions.push_back(f); }
    for (FunctionSeed f : more.functions()) { f.section = kMore; rel.functions.push_back(f); }
    rel.targets = targets;
    rel.pointers.push_back({12, kData, 0, kMore});

    std::string error;
    if (save(game, folder / "game", &error) && save(rel, folder / "rel", &error)) return 0;
    std::fprintf(stderr, "%s\n", error.c_str());
    return 1;
}
