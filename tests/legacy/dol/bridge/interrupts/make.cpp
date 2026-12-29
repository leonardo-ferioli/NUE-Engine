// A program with handlers of its own: what it registers in the table, and code that is interrupted while it holds numbers in every register.
#include "guest_asm.hpp"
#include "interrupts/places.hpp"
#include "nue_legacy/ppc/program.hpp"

#include <cstdio>

using namespace nue::legacy::ppc;
using namespace nue::legacy::ppc::test;

namespace {
using List = std::vector<Word>;
List operator+(List a, const List& b) { a.insert(a.end(), b.begin(), b.end()); return a; }

const List kNotesInR12 = {lis(12, int(kNotes >> 16))};
List count(int offset) { return {i(Op::lwz, 11, offset, 12), i(Op::addi, 11, 11, 1), i(Op::stw, 11, offset, 12)}; }
// Everything a handler may leave behind: the scratch registers, CTR, XER, CR0 and CR7, two floating-point registers.
const List kSpoil = {li(0, -1), li(3, -3), li(4, -4), li(5, -5), li(6, -6), li(7, -7), li(8, -8), li(9, -9), li(10, -10), mtctr(5), i(Op::mtspr, 1, 6), i(Op::cmpi, 0, 0, 5, 0),
                     i(Op::cmpi, 7, 0, 5, 0), i(Op::lfs, 0, kNumber, 12), i(Op::lfs, 1, kNumber, 12), i(Op::lfs, 13, kNumber, 12), li(11, -11), li(12, -12)};
}  // namespace

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    Code c(Cpu::Gekko, 0x80003100);
    // void on_video(number, context): notes, acknowledges, and runs a loop, where nothing may interrupt it
    c.function("on_video", kNotesInR12 + List{i(Op::stw, 3, kNumber, 12), i(Op::stw, 4, kContextSeen, 12), i(Op::mfmsr, 5), i(Op::stw, 5, kMsrSeen, 12), i(Op::stw, 1, kStackSeen, 12)} +
        count(kCalls) + count(kInside) + List{i(Op::lwz, 10, kDeepest, 12), i(Op::cmpl, 0, 0, 11, 10), bc_to(4, 1, 2), i(Op::stw, 11, kDeepest, 12)} +
        List{lis(9, int(kAcknowledge >> 16)), li(8, 1), i(Op::sth, 8, int(kAcknowledge & 0xFFFF), 9), li(7, 200), mtctr(7), bdnz(0)} +
        List{i(Op::lwz, 11, kInside, 12), i(Op::addi, 11, 11, -1), i(Op::stw, 11, kInside, 12), li(7, 1), i(Op::stw, 7, kFlag, 12)} + kSpoil + List{blr()});
    // void on_decrementer(exception, context)
    c.function("on_decrementer", kNotesInR12 + List{i(Op::stw, 3, kNumber, 12), i(Op::stw, 4, kContextSeen, 12)} + count(kTicks) + kSpoil + List{blr()});

    c.function("enable", {i(Op::mfmsr, 3), i(Op::ori, 4, 3, 0x8000), i(Op::mtmsr, 4), i(Op::rlwinm, 3, 3, 17, 31, 31), blr()});
    c.function("disable", {i(Op::mfmsr, 3), i(Op::rlwinm, 4, 3, 0, 17, 15), i(Op::mtmsr, 4), i(Op::rlwinm, 3, 3, 17, 31, 31), blr()});
    // u32 spin(u32* flag): until somebody sets it, and nothing in the loop calls anybody
    c.function("spin", {i(Op::lwz, 4, 0, 3), i(Op::cmpi, 0, 0, 4, 0), beq(-2), mr(3, 4), blr()});
    // void once(): one backward branch
    c.function("once", {li(3, 2), i(Op::addi, 3, 3, -1), i(Op::cmpi, 0, 0, 3, 0), bne(-2), blr()});

    // u32 mix(rounds): twelve registers, CTR, XER's carry, CR1 and four floating-point registers depend on one another in every round
    c.function("mix", {mtctr(3), lis(0, 0x1357), li(3, 3), li(4, 5), li(5, 7), li(6, 11), li(7, 13), li(8, 17), li(9, 19), li(10, 23), li(11, 29), li(12, 31),
        i(Op::cmpi, 1, 0, 3, 3), i(Op::addc, 3, 3, 12),
        i(Op::adde, 3, 3, 4), i(Op::adde, 4, 4, 5), i(Op::xor_, 5, 5, 3), i(Op::rlwinm, 6, 6, 5, 0, 31), i(Op::addc, 6, 6, 5), i(Op::adde, 7, 7, 6), i(Op::xor_, 8, 8, 7),
        i(Op::rlwinm, 9, 9, 11, 0, 31), i(Op::add, 9, 9, 8), i(Op::subf, 10, 9, 10), i(Op::xor_, 11, 11, 10), i(Op::add, 12, 12, 11), i(Op::add, 0, 0, 12), i(Op::xor_, 3, 3, 0),
        bc_to(4, 6, 2), i(Op::addi, 4, 4, 1), i(Op::cmpl, 1, 0, 3, 4), bdnz(-17),
        i(Op::add, 3, 3, 4), i(Op::add, 3, 3, 5), i(Op::xor_, 3, 3, 6), i(Op::add, 3, 3, 7), i(Op::xor_, 3, 3, 8), i(Op::add, 3, 3, 9), i(Op::xor_, 3, 3, 10), i(Op::add, 3, 3, 11),
        i(Op::xor_, 3, 3, 12), blr()});
    // f64 sum(rounds, step): f1 += f2, f0 counts with it, f13 holds the step
    c.function("sum", {mtctr(3), i(Op::fmr, 13, 1), i(Op::fmr, 0, 1), i(Op::fadd, 0, 0, 13), i(Op::fadd, 1, 1, 0), bdnz(-2), blr()});

    const Program p = c.program(c.address("spin"), kNotes, {}, 0x400);
    std::string error;
    if (save(p, std::filesystem::path(argv[1]) / "program", &error)) return 0;
    std::fprintf(stderr, "%s\n", error.c_str());
    return 1;
}
