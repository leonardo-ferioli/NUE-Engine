// A program without a single symbol: the recompiler gets the address of `main`, and has to find the rest. `u32 main(u32 which, u32 k)` calls one function for each number,
// through a switch of its own:
//
//   the shapes of switches.hpp, by their place in the list, then
//   kChosen   chosen(k, 0) + chosen(k, 1): one bctr for two tables, in a function without a frame
//   kFramed   the same in one that has a frame, which makes it flat
//   kLanding  jumps into a run of eight additions, k further on
//   kHidden   calls a function whose address stands in data and nowhere else
//   kSaved    keeps three registers with the compiler's helpers: k + 3
//   kTail     a chain of functions that end in jumps: k + 6
//   others    0xFFFFFFFF
//
// make_*.cpp write it for the recompiler; run.cpp builds the same listing to know where things are.
#pragma once
#include "analyse/switches.hpp"
#include "nue_legacy/ppc/program.hpp"

#include <cstdio>
#include <filesystem>

namespace nue::legacy::ppc::test {

enum : uint32_t { kChosen, kFramed, kLanding, kHidden, kSaved, kTail, kOthers };

inline std::vector<const Shape*> shapes_for(Cpu cpu) {
    std::vector<const Shape*> list;
    for (const Shape& s : all_shapes()) if (!s.cell || cpu == Cpu::Cell) list.push_back(&s);
    return list;
}

inline Listing whole_program(Cpu cpu) {
    const bool wide = cpu == Cpu::Cell;
    Listing l(cpu);
    const std::vector<const Shape*> list = shapes_for(cpu);
    const std::vector<std::string> others = {"chosen_twice", "framed_twice", "landing", "through_pointer", "saves", "tail_first"};

    // The TOC is in the middle of what it reaches, as linkers put it.
    l.data("toc", {raw(0)});
    l.bases(wide ? "toc" : "");

    std::vector<Word> table;
    for (size_t n = 0; n < list.size() + others.size(); ++n) table.push_back(address("main" + std::to_string(n)));
    l.function("main", join(enter(cpu), {shapes::more_than(3, int(table.size()) - 1), shapes::above("mainnone"), shapes::times4(0, 3), high(5, "maintable"), low(5, 5, "maintable"),
        i(Op::lwzx, 0, 5, 0), mtctr(0), mr(3, 4), bctr()}));
    for (size_t n = 0; n < table.size(); ++n) l.block("main" + std::to_string(n), {bl(n < list.size() ? std::string(list[n]->name) : others[n - list.size()]), b("mainout")});
    l.block("mainnone", {li(3, -1)});
    l.block("mainout", leave(cpu));
    l.data("maintable", table);
    for (const Shape* s : list) { s->write(l, s->name); l.gap(std::string(s->name) + "padding", {raw(0)}); }

    const auto two_tables = [&](const std::string& f, bool framed) {
        const std::vector<Word> end = framed ? leave(cpu) : std::vector<Word>{blr()};
        l.function(f, join(framed ? enter(cpu) : std::vector<Word>{}, {shapes::more_than(3, 1), shapes::above(f + "none"), high(5, f + "one"), low(5, 5, f + "one"), i(Op::cmpi, 0, 0, 4, 0), beq(3),
            high(5, f + "two"), low(5, 5, f + "two"), shapes::times4(0, 3), i(Op::lwzx, 0, 5, 0), mtctr(0), bctr()}));
        l.block(f + "0", join({li(3, 100)}, end));
        l.block(f + "1", join({li(3, 110)}, end));
        l.block(f + "none", join({li(3, 999)}, end));
        l.data(f + "one", {address(f + "0"), address(f + "1")});
        l.data(f + "two", {address(f + "1"), address(f + "0")});
    };
    const auto twice = [&](const std::string& f, const std::string& callee) {   // f(k, 0) + 2 * f(k, 1)
        l.function(f, join(enter(cpu), {i(Op::stw, 3, 0x70, 1), li(4, 0), bl(callee), i(Op::stw, 3, 0x74, 1), i(Op::lwz, 3, 0x70, 1), li(4, 1), bl(callee), i(Op::lwz, 4, 0x74, 1),
            i(Op::add, 3, 3, 3), i(Op::add, 3, 3, 4)}));
        l.block(f + "end", leave(cpu));
    };
    twice("chosen_twice", "chosen");
    two_tables("chosen", false);
    twice("framed_twice", "framed");
    two_tables("framed", true);

    l.function("landing", {li(5, 0), high(12, "run"), shapes::times4(0, 3), low(12, 12, "run"), i(Op::add, 12, 12, 0), mtctr(12), bctr()});
    l.block("run", join(std::vector<Word>(8, i(Op::addi, 5, 5, 1)), {mr(3, 5), blr()}));

    // On the Cell a pointer to a function is one to its descriptor, and the caller loads the code and its TOC from there.
    std::vector<Word> call = enter(cpu);
    if (wide) for (const Word& w : {by_toc(Op::lwz, 12, "slot"), i(Op::std, 2, 40, 1), i(Op::lwz, 0, 0, 12), i(Op::lwz, 2, 4, 12), mtctr(0), bctrl(), i(Op::ld, 2, 40, 1)}) call.push_back(w);
    else for (const Word& w : {high(12, "slot"), at_label(Op::lwz, 12, 12, "slot"), mtctr(12), bctrl()}) call.push_back(w);
    l.function("through_pointer", join(call, leave(cpu)));
    l.gap("numbers", {raw(0x3F800000), raw(0x40490FDB), raw(0x00000003)});
    l.function("hidden", {i(Op::addi, 3, 3, 7), blr()});
    l.data("descriptor", {address("hidden"), address("toc")});
    l.data("slot", {address(wide ? "descriptor" : "hidden")});

    // r29 to r31, with the helpers of the processor's compilers. The last one returns for its caller.
    const std::vector<Word> work = {mr(29, 3), li(30, 1), li(31, 2), i(Op::add, 3, 29, 30), i(Op::add, 3, 3, 31)};
    if (wide) {
        l.function("saves", join({mflr(0), bl("save29"), i(Op::stdu, 1, -0x100, 1)}, join(work, {i(Op::addi, 1, 1, 0x100), b("restore29")})));
        std::vector<Word> save, restore;
        for (int r = 14; r < 32; ++r) save.push_back(i(Op::std, r, (r - 32) * 8, 1));
        for (int r = 14; r < 32; ++r) restore.push_back(i(Op::ld, r, (r - 32) * 8, 1));
        l.function("save14", {save.begin(), save.begin() + 15});
        l.block("save29", join({save.begin() + 15, save.end()}, {i(Op::std, 0, 16, 1), blr()}));
        l.function("restore14", {restore.begin(), restore.begin() + 15});
        l.block("restore29", join({restore.begin() + 15, restore.end()}, {i(Op::ld, 0, 16, 1), mtlr(0), blr()}));
    } else {
        l.function("saves", join({mflr(0), i(Op::stw, 0, 4, 1), mr(11, 1), i(Op::stwu, 1, -0x60, 1), bl("save29")}, join(work, {i(Op::addi, 11, 1, 0x60), b("restore29")})));
        std::vector<Word> save, restore;
        for (int r = 14; r < 32; ++r) save.push_back(i(Op::stw, r, (r - 32) * 4, 11));
        for (int r = 14; r < 32; ++r) restore.push_back(i(Op::lwz, r, (r - 32) * 4, 11));
        l.function("save14", {save.begin(), save.begin() + 15});
        l.block("save29", join({save.begin() + 15, save.end()}, {blr()}));
        l.function("restore14", {restore.begin(), restore.begin() + 15});
        l.block("restore29", join({restore.begin() + 15, restore.end()}, {i(Op::lwz, 0, 4, 11), mtlr(0), mr(1, 11), blr()}));
    }

    l.function("tail_first", {i(Op::addi, 3, 3, 1), b("tail_second")});
    l.gap("more_numbers", {raw(7), raw(0)});
    l.function("tail_third", {i(Op::addi, 3, 3, 3), blr()});
    l.function("tail_second", {i(Op::cmpi, 0, 0, 3, 0), i(Op::addi, 3, 3, 2), bc(4, 2, "tail_third"), i(Op::addi, 3, 3, 3), blr()});
    return l;
}

inline int write_whole_program(int argc, char** argv, Cpu cpu) {
    if (argc != 2) return 2;
    std::string error;
    if (save(whole_program(cpu).program("main", false), std::filesystem::path(argv[1]) / "program", &error)) return 0;
    std::fprintf(stderr, "%s\n", error.c_str());
    return 1;
}

}  // namespace nue::legacy::ppc::test
