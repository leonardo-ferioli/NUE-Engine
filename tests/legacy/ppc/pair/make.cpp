// A guest of two programs recompiled apart, as a game and a library of its own are: each calls the other, through the function table.
#include "guest_asm.hpp"
#include "pair/places.hpp"

#include <cstdio>

using namespace nue::legacy::ppc;
using namespace nue::legacy::ppc::test;

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    const std::filesystem::path folder = argv[1];
    // game: u32 start(a) { return part(a) + 1; }      u32 back(a) { return a + a; }
    Code game(Cpu::Espresso, kGame);
    game.function("start", {mflr(0), i(Op::stwu, 1, -16, 1), i(Op::stw, 0, 20, 1), raw(0x48000001) /* bl part */, i(Op::addi, 3, 3, 1), i(Op::lwz, 0, 20, 1), mtlr(0), i(Op::addi, 1, 1, 16), blr()});
    const uint32_t back = game.function("back", {i(Op::add, 3, 3, 3), blr()});
    Program g = game.program(kGame);
    g.name = "game";
    g.imports.push_back({kPart, "part", "part", 0, false});
    g.targets.push_back({kGame + 3 * 4, kPpcAbsolute, kPart, kPpcAbsolute, 10});
    // part: u32 part(a) { return back(a) + 100; }
    Code part(Cpu::Espresso, kPart);
    part.function("part", {mflr(0), i(Op::stwu, 1, -16, 1), i(Op::stw, 0, 20, 1), raw(0x48000001) /* bl back */, i(Op::addi, 3, 3, 100), i(Op::lwz, 0, 20, 1), mtlr(0), i(Op::addi, 1, 1, 16), blr()});
    Program p = part.program(kPart);
    p.name = "part";
    p.imports.push_back({back, "game", "back", 0, false});
    p.targets.push_back({kPart + 3 * 4, kPpcAbsolute, back, kPpcAbsolute, 10});
    std::string error;
    if (save(g, folder / "game", &error) && save(p, folder / "part", &error)) return 0;
    std::fprintf(stderr, "%s\n", error.c_str());
    return 1;
}
