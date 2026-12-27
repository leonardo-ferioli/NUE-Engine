// Routines as people write them by hand: LR and CTR lead to places inside. options.toml names their addresses.
#include "guest_asm.hpp"
#include "nue_legacy/ppc/program.hpp"

#include <cstdio>

inline int write_flat_guest(int argc, char** argv, nue::legacy::ppc::Cpu cpu) {
    using namespace nue::legacy::ppc;
    using namespace nue::legacy::ppc::test;
    if (argc != 2) return 2;
    Code c(cpu, 0x80003100);
    // `lis reg; ori reg` of an address
    const auto high = [](int r, uint32_t address) { return i(Op::addis, r, 0, int32_t(int16_t(address >> 16))); };
    const auto low = [](int r, uint32_t address) { return i(Op::ori, r, r, int32_t(address & 0xFFFF)); };

    // 1111: jumps through LR to a label it made from bl .+4 (+10), calls a routine of its own (+100, and back: +1000), jumps through CTR to a label it made with
    // lis and ori, and returns through CTR
    const uint32_t wander = c.here();
    c.function("wander", {mflr(12), li(3, 1), bl_words(1), mflr(11), i(Op::addi, 11, 11, 6 * 4), mtlr(11), blr(), li(3, -1), blr(),
        /* 9 */ i(Op::addi, 3, 3, 10), bl_words(12), i(Op::addi, 3, 3, 1000), high(11, wander + 17 * 4), low(11, wander + 17 * 4), mtctr(11), bctr(), li(3, -1),
        /* 17 */ mtctr(12), bctr(), li(3, -1), blr(), nop(),
        /* 22 */ i(Op::addi, 3, 3, 100), blr()});
    c.skip_to(0x80003200);
    // a jump to another function through LR; that one returns to the caller of this
    c.function("away", {mflr(0), mtlr(4), blr()});
    c.function("finish", {mtlr(0), i(Op::addi, 3, 3, 5), blr()});
    c.skip_to(0x80003300);
    // u32 triangle(n): calls itself, which is a jump with the return address on the guest's stack only
    c.function("triangle", {mflr(0), i(Op::stwu, 1, -16, 1), i(Op::stw, 0, 20, 1), i(Op::stw, 31, 12, 1), mr(31, 3), i(Op::cmpi, 0, 0, 3, 0), beq(3), i(Op::addi, 3, 3, -1), bl("triangle"),
        i(Op::add, 3, 3, 31), i(Op::lwz, 31, 12, 1), i(Op::lwz, 0, 20, 1), mtlr(0), i(Op::addi, 1, 1, 16), blr()});
    c.skip_to(0x80003400);
    // three doors: at its start 111, one instruction further r3 + 110, two further r3 + 100
    const uint32_t doors = c.function("doors", {li(3, 1), i(Op::addi, 3, 3, 10), i(Op::addi, 3, 3, 100), blr()});
    c.function("front", {b("doors")});
    c.function("sneak", {li(3, 5), raw(0x48000000 | ((doors + 8 - (c.here() + 4)) & 0x03FFFFFC))});
    c.skip_to(0x80003500);
    // a switch that nobody resolved: the table is in data
    const uint32_t pick = c.function("pick", {i(Op::add, 5, 3, 3), i(Op::add, 5, 5, 5), i(Op::lwzx, 5, 4, 5), mtctr(5), bctr(), li(3, 11), blr(), li(3, 22), blr(), li(3, 33), blr()});
    c.skip_to(0x80003600);
    // calls through CTR, to a routine of its own, and through LR, to the function in r4
    const uint32_t mixed = c.here();
    c.function("mixed", {mflr(12), high(11, mixed + 9 * 4), low(11, mixed + 9 * 4), mtctr(11), bctrl(), mtlr(4), blrl(), mtlr(12), blr(), i(Op::addi, 3, 3, 7), blr()});
    c.function("add5", {i(Op::addi, 3, 3, 5), blr()});
    c.skip_to(0x80003700);
    // 1111: bounce goes on in the middle of the function that called it, whose blr must come back to the call
    const uint32_t loopback = c.function("loopback", {mflr(12), li(3, 1), bl("bounce"), i(Op::addi, 3, 3, 1000), mtlr(12), blr(), i(Op::addi, 3, 3, 10), blr()});
    c.function("bounce", {i(Op::addi, 3, 3, 100), raw(0x48000000 | ((loopback + 6 * 4 - (c.here() + 4)) & 0x03FFFFFC))});

    Program p = c.program(wander, 0x80010000, {pick + 5 * 4, pick + 7 * 4, pick + 9 * 4});
    std::string error;
    if (save(p, std::filesystem::path(argv[1]) / "program", &error)) return 0;
    std::fprintf(stderr, "%s\n", error.c_str());
    return 1;
}
