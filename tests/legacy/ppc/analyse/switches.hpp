// Every shape in which a compiler writes a switch, as a function u32 <shape>(u32 k): 100 + 10 * k for the numbers it has a case for, 999 for the others. switches.cpp looks
// at what the analysis makes of each; make.hpp puts them into a program that run.cpp runs.
#pragma once
#include "analyse/listing.hpp"

namespace nue::legacy::ppc::test {

struct Shape {
    const char* name;
    void (*write)(Listing& l, const std::string& name);
    uint32_t cases;             // k below this has a case
    uint32_t first;             // and not below this
    uint32_t reg;               // the register that has k at the bctr; 32: none has it, and the switch looks at the address
    bool cell, bounded;         // needs a TOC; goes to the default for other numbers
};

namespace shapes {
inline Word more_than(int r, int most, int field = 0) { return i(Op::cmpli, field, 0, r, most); }
inline Word above(const std::string& label, int field = 0) { return bc(12, 4 * field + 1, label); }                     // bgt
inline Word times4(int a, int s) { return i(Op::rlwinm, a, s, 2, 0, 29); }                                              // slwi a, s, 2

inline void add_cases(Listing& l, const std::string& f, int first, int count) {
    for (int k = first; k < first + count; ++k) l.block(f + std::to_string(k), {li(3, 100 + 10 * k), blr()});
    l.block(f + "none", {li(3, 999), blr()});
}
inline std::vector<Word> addresses(const std::string& f, int first, int count) {
    std::vector<Word> words;
    for (int k = first; k < first + count; ++k) words.push_back(address(f + std::to_string(k)));
    return words;
}
inline std::vector<Word> distances(const std::string& f, int count) {
    std::vector<Word> words;
    for (int k = 0; k < count; ++k) words.push_back(offset_from(f + std::to_string(k), f + "table"));
    return words;
}

// CodeWarrior: the table in data, its entries addresses.
inline void absolute(Listing& l, const std::string& f) {
    l.function(f, {more_than(3, 4), above(f + "none"), high(4, f + "table"), times4(0, 3), low(4, 4, f + "table"), i(Op::lwzx, 0, 4, 0), mtctr(0), bctr()});
    add_cases(l, f, 0, 5);
    l.data(f + "table", addresses(f, 0, 5));
}
// The same with the number overwritten on the way, and the addresses added first.
inline void overwritten(Listing& l, const std::string& f) {
    l.function(f, {more_than(3, 3, 6), upper(5, f + "table"), above(f + "none", 6), lower(5, 5, f + "table"), times4(3, 3), i(Op::add, 3, 5, 3), i(Op::lwz, 3, 0, 3), mtctr(3), bctr()});
    add_cases(l, f, 0, 4);
    l.data(f + "table", addresses(f, 0, 4));
}
// Cases that do not begin with 0: the number less the first one is compared, and nobody keeps it.
inline void moved(Listing& l, const std::string& f) {
    l.function(f, {i(Op::addi, 0, 3, -5), more_than(0, 3), above(f + "none"), times4(0, 0), high(3, f + "table"), low(3, 3, f + "table"), i(Op::lwzx, 0, 3, 0), mtctr(0), bctr()});
    add_cases(l, f, 5, 4);
    l.data(f + "table", addresses(f, 5, 4));
}
// Two signed comparisons, and the way to the table is the one that jumps.
inline void signed_number(Listing& l, const std::string& f) {
    l.function(f, {i(Op::cmpi, 1, 0, 3, 0), bc(12, 4, f + "none"), i(Op::cmpi, 7, 0, 3, 4), bc(12, 28, f + "go"), b(f + "none")});
    l.block(f + "go", {times4(9, 3), high(8, f + "table"), low(8, 8, f + "table"), i(Op::lwzx, 9, 9, 8), mtctr(9), bctr()});
    add_cases(l, f, 0, 4);
    l.data(f + "table", addresses(f, 0, 4));
}
// Three bits of the number say where to: no comparison.
inline void masked(Listing& l, const std::string& f) {
    l.function(f, {i(Op::rlwinm, 0, 3, 2, 27, 29), high(4, f + "table"), low(4, 4, f + "table"), i(Op::lwzx, 12, 4, 0), mtctr(12), bctr()});
    add_cases(l, f, 0, 8);
    l.data(f + "table", addresses(f, 0, 8));
}
// The number comes out of a variable whose address is constant; what the file has there is no number to count on.
inline void variable(Listing& l, const std::string& f) {
    l.function(f, {high(6, f + "variable"), at_label(Op::stw, 3, 6, f + "variable"), high(7, f + "variable"), at_label(Op::lwz, 9, 7, f + "variable"), more_than(9, 2), above(f + "none"),
        high(4, f + "table"), times4(0, 9), low(4, 4, f + "table"), i(Op::lwzx, 0, 4, 0), mtctr(0), bctr()});
    add_cases(l, f, 0, 3);
    l.data(f + "variable", {raw(1)});
    l.data(f + "table", addresses(f, 0, 3));
}
// An interpreter: the table is found once, before the loop, and the first number has no handler. 0 would be a jump to address 0.
inline void looped(Listing& l, const std::string& f) {
    const bool wide = l.cpu() == Cpu::Cell;
    std::vector<Word> begin = enter(l.cpu());
    for (const Word& w : {i(wide ? Op::std : Op::stw, 31, 0x70, 1), i(wide ? Op::std : Op::stw, 30, 0x68, 1), high(31, f + "table"), low(31, 31, f + "table"), mr(30, 3), li(5, 0)}) begin.push_back(w);
    l.function(f, begin);
    l.block(f + "next", {more_than(30, 4), above(f + "none"), times4(0, 30), i(Op::lwzx, 0, 31, 0), mtctr(0), bctr()});
    l.block(f + "4", {i(Op::addi, 30, 30, -1), i(Op::addi, 5, 5, 10), i(Op::stw, 5, 0x60, 1), bl(f + "step"), i(Op::lwz, 5, 0x60, 1), b(f + "next")});
    l.block(f + "3", {i(Op::addi, 30, 30, -1), i(Op::addi, 5, 5, 10), b(f + "next")});
    l.block(f + "2", {i(Op::addi, 30, 30, -1), i(Op::addi, 5, 5, 10), b(f + "next")});
    l.block(f + "1", {i(Op::addi, 3, 5, 110), b(f + "out")});
    l.block(f + "none", {li(3, 999)});
    std::vector<Word> end = {i(wide ? Op::ld : Op::lwz, 31, 0x70, 1), i(wide ? Op::ld : Op::lwz, 30, 0x68, 1)};
    l.block(f + "out", join(end, leave(l.cpu())));
    l.function(f + "step", {li(3, 1), li(4, 2), li(5, 3), li(0, 4), blr()});
    l.data(f + "table", {raw(0), address(f + "1"), address(f + "2"), address(f + "3"), address(f + "4")});
}
// Entries of one byte, counted in instructions from the first case, and of two bytes.
inline void bytes(Listing& l, const std::string& f) {
    l.function(f, {more_than(3, 3), above(f + "none"), high(4, f + "table"), low(4, 4, f + "table"), i(Op::lbzx, 0, 4, 3), times4(0, 0), high(12, f + "0"), low(12, 12, f + "0"),
        i(Op::add, 12, 12, 0), mtctr(12), bctr()});
    add_cases(l, f, 0, 4);
    l.data(f + "table", {raw(0x00020406)});
}
inline void halves(Listing& l, const std::string& f) {
    l.function(f, {more_than(3, 3), above(f + "none"), high(4, f + "table"), i(Op::rlwinm, 0, 3, 1, 0, 30), low(4, 4, f + "table"), i(Op::lhzx, 0, 4, 0), high(12, f + "0"), low(12, 12, f + "0"),
        i(Op::add, 12, 12, 0), mtctr(12), bctr()});
    add_cases(l, f, 0, 4);
    l.data(f + "table", {raw(0x00000008), raw(0x00100018)});
}
// Green Hills: a row of `b` behind the bctr.
inline void row(Listing& l, const std::string& f) {
    l.function(f, {more_than(3, 4), above(f + "none"), high(12, f + "row"), times4(0, 3), low(12, 12, f + "row"), i(Op::add, 12, 12, 0), mtctr(12), bctr()});
    std::vector<Word> words;
    for (int k = 0; k < 5; ++k) words.push_back(b(f + std::to_string(k)));
    l.block(f + "row", words);
    add_cases(l, f, 0, 5);
}
// The same where nobody compares, because the program knows better.
inline void open_row(Listing& l, const std::string& f) {
    l.function(f, {high(12, f + "row"), times4(0, 3), low(12, 12, f + "row"), i(Op::add, 12, 12, 0), mtctr(12), bctr()});
    std::vector<Word> words;
    for (int k = 0; k < 4; ++k) words.push_back(b(f + std::to_string(k)));
    l.block(f + "row", words);
    add_cases(l, f, 0, 4);
}
// The way of GCC on the PlayStation 3: the table follows the bctr, its entries count from itself, and its address is in the TOC.
inline std::vector<Word> relative_jump() { return {i(Op::rldic, 9, 3, 2, 30), i(Op::lwax, 0, 9, 11), i(Op::add, 0, 0, 11), mtctr(0), bctr()}; }
inline void relative(Listing& l, const std::string& f) {
    l.function(f, join({more_than(3, 5, 7), above(f + "none", 7), by_toc(Op::lwz, 11, f + "slot")}, relative_jump()));
    l.gap(f + "table", distances(f, 6));
    add_cases(l, f, 0, 6);
    l.data(f + "slot", {address(f + "table")});
}
// The table's address among other constants, whose address is in the TOC.
inline void relative_far(Listing& l, const std::string& f) {
    l.function(f, join({by_toc(Op::lwz, 8, f + "slot"), more_than(3, 5, 7), above(f + "none", 7), i(Op::lwz, 11, 4, 8)}, relative_jump()));
    l.gap(f + "table", distances(f, 6));
    add_cases(l, f, 0, 6);
    l.data(f + "slot", {address(f + "constants")});
    l.data(f + "constants", {raw(17), address(f + "table")});
}
// And with the address put into the frame, because registers were short.
inline void relative_kept(Listing& l, const std::string& f) {
    l.function(f, join({i(Op::stdu, 1, -0x80, 1), by_toc(Op::lwz, 10, f + "slot"), i(Op::std, 10, 0x70, 1), more_than(3, 5, 7), above(f + "none", 7), i(Op::ld, 11, 0x70, 1)}, relative_jump()));
    l.gap(f + "table", distances(f, 6));
    for (int k = 0; k < 6; ++k) l.block(f + std::to_string(k), {li(3, 100 + 10 * k), b(f + "out")});
    l.block(f + "none", {li(3, 999)});
    l.block(f + "out", {i(Op::addi, 1, 1, 0x80), blr()});
    l.data(f + "slot", {address(f + "table")});
}
// Nobody sees where the address comes from: a function gives it, as a program with a TOC for each of its parts would.
inline void relative_unknown(Listing& l, const std::string& f) {
    std::vector<Word> begin = join(enter(l.cpu()), {i(Op::stw, 3, 0x70, 1), bl(f + "base"), mr(11, 3), i(Op::lwz, 3, 0x70, 1), more_than(3, 5, 7), above(f + "none", 7)});
    l.function(f, join(begin, relative_jump()));
    l.gap(f + "table", distances(f, 6));
    for (int k = 0; k < 6; ++k) l.block(f + std::to_string(k), {li(3, 100 + 10 * k), b(f + "out")});
    l.block(f + "none", {li(3, 999)});
    l.block(f + "out", leave(l.cpu()));
    l.function(f + "base", {by_toc(Op::lwz, 3, f + "slot"), blr()});
    l.data(f + "slot", {address(f + "table")});
}
}  // namespace shapes

inline const std::vector<Shape>& all_shapes() {
    static const std::vector<Shape> list = {
        {"absolute", shapes::absolute, 5, 0, 3, false, true},        {"overwritten", shapes::overwritten, 4, 0, 32, false, true},  {"moved", shapes::moved, 9, 5, 32, false, true},
        {"signed", shapes::signed_number, 4, 0, 3, false, true},     {"masked", shapes::masked, 8, 0, 32, false, false},           {"variable", shapes::variable, 3, 0, 9, false, true},
        {"looped", shapes::looped, 5, 1, 32, false, true},           {"bytes", shapes::bytes, 4, 0, 3, false, true},               {"halves", shapes::halves, 4, 0, 3, false, true},
        {"row", shapes::row, 5, 0, 3, false, true},                  {"open_row", shapes::open_row, 4, 0, 32, false, false},       {"relative", shapes::relative, 6, 0, 3, true, true},
        {"relative_far", shapes::relative_far, 6, 0, 32, true, true}, {"relative_kept", shapes::relative_kept, 6, 0, 32, true, true},
        {"relative_unknown", shapes::relative_unknown, 6, 0, 32, true, true}};
    return list;
}

}  // namespace nue::legacy::ppc::test
