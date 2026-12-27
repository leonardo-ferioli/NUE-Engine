// What the analysis takes for constant: stores to the write-gather pipe, and quantisation registers that nobody writes. A store that is missed runs a little slower; one that is
// taken for a store to the pipe and is none loses what the game wrote. So most of these are stores that must not count.
#include "analyse/look.hpp"

#include <set>
#include <utility>

using namespace nue::legacy::ppc;
using namespace nue::legacy::ppc::test;

namespace {
constexpr uint32_t kPipe = 0xCC008000;
constexpr int kHigh = int16_t(0xCC01);                                          // lis r, 0xCC01 and a displacement of -0x8000

Word to_pipe(int base, int displacement = -0x8000) { return i(Op::stfs, 1, displacement, base); }
Word frame(Op op, int r, int at) { return i(op, r, at, 1); }

// A program of one function f, made by `write`. The labels name the stores.
struct Case {
    const char* what;
    void (*write)(Listing& l);
    std::vector<std::string> proved;                                            // each other store is none
};
const Case kCases[] = {
    {"one block", [](Listing& l) {
        l.function("f", {lis(3, kHigh)});
        for (const auto& [name, op] : {std::pair{"a", Op::stfs}, std::pair{"b", Op::stb}, std::pair{"c", Op::sth}, std::pair{"d", Op::stw}, std::pair{"e", Op::stfd}}) l.block(name, {i(op, 1, -0x8000, 3)});
        l.block("g", {i(Op::stw, 1, -0x7FFC, 3)});                              // the pipe is 32 bytes of addresses
        l.block("h", {i(Op::stw, 1, -0x7FE0, 3), i(Op::stw, 1, 0, 3), blr()});                    // and no more
     }, {"a", "b", "c", "d", "e", "g"}},
    {"other ways to the address", [](Listing& l) {
        l.function("f", {lis(4, int16_t(0xCC00)), i(Op::ori, 4, 4, 0x8000)});
        l.block("a", {i(Op::stw, 5, 0, 4)});
        l.block("b", {i(Op::psq_st, 1, 0, 4, 0, 5)});
        l.block("setup", {li(6, 0), mr(7, 4), i(Op::addi, 8, 4, -16)});
        l.block("c", {i(Op::stwx, 5, 7, 6)});
        l.block("d", {i(Op::stwbrx, 5, 0, 7)});
        l.block("e", {i(Op::stwu, 5, 16, 8)});
        l.block("g", {i(Op::stb, 5, 1, 8), blr()});                             // r8 is the pipe now
     }, {"a", "b", "c", "d", "e", "g"}},
    // lis at the top, a loop, a condition in it: the address is the same on every way.
    {"through blocks", [](Listing& l) {
        l.function("f", {lis(3, kHigh), mtctr(5), i(Op::cmpi, 0, 0, 5, 0), bc(12, 2, "out")});
        l.block("loop", {i(Op::cmpi, 0, 0, 6, 0), bc(12, 2, "b")});
        l.block("a", {to_pipe(3)});
        l.block("b", {to_pipe(3), i(Op::addi, 6, 6, -1), bc(16, 0, "loop")});
        l.block("out", {blr()});
     }, {"a", "b"}},
    // In a register that a call leaves alone, and in one that it does not.
    {"over a call", [](Listing& l) {
        l.function("f", join(enter(l.cpu()), {frame(Op::stw, 31, 0x70), lis(31, kHigh), lis(3, kHigh)}));
        l.block("a", {to_pipe(3), bl("other")});
        l.block("b", {to_pipe(31)});
        l.block("c", {to_pipe(3)});
        l.block("end", join({frame(Op::lwz, 31, 0x70)}, leave(l.cpu())));
        l.function("other", {blr()});
     }, {"a", "b"}},
    // One of two ways comes with another number.
    {"different ways", [](Listing& l) {
        l.function("f", {lis(3, kHigh), i(Op::cmpi, 0, 0, 5, 0), bc(12, 2, "a"), i(Op::addi, 3, 3, 0x100)});
        l.block("a", {to_pipe(3), blr()});
     }, {}},
    // The loop moves the address on: only the first time it is the pipe.
    {"moved in a loop", [](Listing& l) {
        l.function("f", {lis(3, kHigh), mtctr(5)});
        l.block("a", {to_pipe(3), i(Op::addi, 3, 3, 4), bc(16, 0, "a"), blr()});
     }, {}},
    // Handed over by the caller, and loaded from a pointer.
    {"not said here", [](Listing& l) {
        l.function("f", {});
        l.block("a", {to_pipe(3), i(Op::lwz, 4, 0, 5)});
        l.block("b", {to_pipe(4), blr()});
     }, {}},
    // The second small data area holds constants; the first one variables, whatever they are at first.
    {"small data", [](Listing& l) {
        l.data("sda2", {raw(0), raw(kPipe)});
        l.data("sda", {raw(kPipe)});
        l.bases("sda2", "sda");
        l.function("f", {i(Op::lwz, 5, 4, 2)});
        l.block("a", {to_pipe(5, 0), i(Op::lwz, 6, 0, 13)});
        l.block("b", {to_pipe(6, 0), blr()});
     }, {"a"}},
    // Out of the frame, where another pointer may have written.
    {"kept in the frame", [](Listing& l) {
        l.function("f", join(enter(l.cpu()), {lis(3, kHigh), frame(Op::stw, 3, 0x40), i(Op::stw, 4, 0, 5), frame(Op::lwz, 6, 0x40)}));
        l.block("a", {to_pipe(6)});
        l.block("end", leave(l.cpu()));
     }, {}},
    // The helper gives back what the caller had in r14 to r31, and the function goes on after it.
    {"after the registers came back", [](Listing& l) {
        l.function("f", join(enter(l.cpu()), {lis(31, kHigh)}));
        l.block("a", {to_pipe(31), i(Op::addi, 11, 1, 0x80), bl("_restgpr_14")});
        l.block("b", {to_pipe(31)});
        l.block("end", leave(l.cpu()));
        std::vector<Word> w;
        for (int r = 14; r < 32; ++r) w.push_back(i(Op::lwz, r, (r - 32) * 4, 11));
        w.push_back(blr());
        l.function("_restgpr_14", w);
     }, {"a"}},
    // Instructions that write several registers.
    {"overwritten together", [](Listing& l) {
        l.function("f", {lis(30, kHigh), i(Op::lmw, 29, 0, 3)});
        l.block("a", {to_pipe(30), lis(6, kHigh), i(Op::lswi, 5, 3, 8)});
        l.block("b", {to_pipe(6), lis(7, kHigh), i(Op::rlwimi, 7, 3, 0, 24, 31)});
        l.block("c", {to_pipe(7), lis(8, kHigh), i(Op::lbzu, 9, 0x40, 8)});
        l.block("d", {to_pipe(8), blr()});
     }, {}},
    // The cases of a switch know what stood before it.
    {"in the cases of a switch", [](Listing& l) {
        l.function("f", {lis(3, kHigh), i(Op::cmpli, 0, 0, 4, 1), bc(12, 1, "none"), high(5, "table"), i(Op::rlwinm, 0, 4, 2, 0, 29), low(5, 5, "table"), i(Op::lwzx, 0, 5, 0), mtctr(0), bctr()});
        l.block("a", {to_pipe(3), blr()});
        l.block("b", {to_pipe(3), blr()});
        l.block("none", {blr()});
        l.data("table", {address("a"), address("b")});
     }, {"a", "b"}},
};

TEST_CASE(pipe_stores) {
    for (const Case& c : kCases)
        for (const bool symbols : {true, false}) {
            Listing l(Cpu::Gekko);
            l.function("start", join(enter(l.cpu()), join({bl("f")}, leave(l.cpu()))));
            c.write(l);
            tool::Unit u;
            u.options.gather_pipe = kPipe;
            CHECK(analysed(u, l.program("start", symbols)).empty());
            std::string found, wanted;
            std::set<uint32_t> expected;
            for (const std::string& name : c.proved) expected.insert(l[name]);
            for (const uint32_t at : std::set<uint32_t>(u.pipe_stores.begin(), u.pipe_stores.end())) found += hex(at) + " ";
            for (const uint32_t at : expected) wanted += hex(at) + " ";
            CHECK_STR(found.c_str(), wanted.c_str());
            if (found != wanted) std::printf("    of \"%s\", which begins at %s\n", c.what, hex(l["f"]).c_str());
        }
}
TEST_CASE(where_no_pipe_is) {
    Listing l(Cpu::Gekko);
    l.function("start", {lis(3, kHigh), to_pipe(3), blr()});
    tool::Unit u;
    CHECK(analysed(u, l.program("start", true)).empty());
    CHECK(u.pipe_stores.empty());                                               // the Wii U has none: options.gather_pipe is 0
    // A flat function may be entered at any place, with anything in its registers.
    tool::Unit flat;
    flat.options.gather_pipe = kPipe;
    flat.options.flat_functions = {l["start"]};
    CHECK(analysed(flat, l.program("start", true)).empty());
    CHECK(flat.pipe_stores.empty() && flat.function_at(l["start"])->flat);
}

// Which GQRs somebody writes, by either number: 912 + n for the system, 896 + n for a program of the Wii U.
TEST_CASE(gqrs) {
    struct Written { Cpu cpu; int spr; int gqr; };                              // -1: that is no GQR there
    for (const Written& w : {Written{Cpu::Gekko, 912, 0}, Written{Cpu::Gekko, 919, 7}, Written{Cpu::Broadway, 914, 2}, Written{Cpu::Espresso, 901, 5}, Written{Cpu::Espresso, 917, 5}, Written{Cpu::Gekko, 901, -1},
                             Written{Cpu::Espresso, 904, -1}, Written{Cpu::Espresso, 920, -1}, Written{Cpu::Gekko, 9, -1}}) {
        Listing l(w.cpu);
        l.function("start", {li(3, 7), blr()});
        l.function("nobody_calls_it", {i(Op::mtspr, w.spr, 3), i(Op::mfspr, 4, 915), blr()});
        tool::Unit u;
        CHECK(analysed(u, l.program("start", false)).empty());
        for (int n = 0; n < 8; ++n) {
            CHECK(u.gqr_known[n] == (n != w.gqr));
            if (u.gqr_known[n] != (n != w.gqr)) std::printf("    GQR%d, and SPR %d is written\n", n, w.spr);
        }
    }
    // OSLoadContext writes all of them, and the bridge answers for it.
    Listing l(Cpu::Gekko);
    l.function("start", join(enter(l.cpu()), join({bl("load_context")}, leave(l.cpu()))));
    l.function("load_context", {i(Op::lwz, 4, 0x1A4, 3), i(Op::mtspr, 913, 4), i(Op::lwz, 4, 0x1A8, 3), i(Op::mtspr, 914, 4), blr()});
    for (const bool restores : {false, true}) {
        tool::Unit u;
        if (restores) u.options.restore_context = {l["load_context"]};
        CHECK(analysed(u, l.program("start", true)).empty());
        CHECK(u.gqr_known[1] == restores && u.gqr_known[2] == restores && u.gqr_known[3]);
    }
}
}  // namespace

TEST_MAIN_BEGIN
RUN(pipe_stores);
RUN(where_no_pipe_is);
RUN(gqrs);
TEST_MAIN_END
