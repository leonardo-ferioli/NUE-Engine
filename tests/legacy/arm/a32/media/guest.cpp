// The guest of the ARMv6: every instruction of cases.inc as a function of its own, called case_<number>, and a few functions as a program has them.
#include "a32/media/model.hpp"
#include "a32_asm.hpp"
#include "nue_legacy/arm/program.hpp"

using namespace arm_test;
using namespace nue::legacy::arm;

static Program armv6() {
    A32Asm a(0x00100000);
    Program p;
    p.name = "armv6";
    p.isa = Isa::V6K;
    const auto begin = [&](const std::string& name, bool thumb = false) {
        a.align(4);
        a.label(name);
        p.functions.push_back({a.here() | uint32_t(thumb), 0, name, false});
    };
    for (size_t n = 0; n < std::size(media_test::kCases); ++n) {
        const media_test::Row& row = media_test::kCases[n];
        begin("case_" + std::to_string(n), row.thumb);
        if (row.thumb) { a.half(row.word); a.t_bx(14); }
        else { a.word(row.word); if (std::strncmp(row.text, "rfe", 3)) a.bx(14); }
    }

    // count_<size>(address, times): adds one to a number that others change at the same time
    const auto count = [&](const std::string& name, uint32_t load, uint32_t store) {
        begin(name);
        a.label(name + "_again");
        a.word(load);                               // ldrex r2, [r0]
        a.add(2, 2, imm(1));
        a.word(store);                              // strex r3, r2, [r0]
        a.cmp(3, imm(0));
        a.b(name + "_again", NE);
        a.subs(1, 1, imm(1));
        a.b(name + "_again", NE);
        a.bx(14);
    };
    count("count_word", 0xE1902F9F, 0xE1803F92);
    count("count_byte", 0xE1D02F9F, 0xE1C03F92);
    count("count_half", 0xE1F02F9F, 0xE1E03F92);
    begin("count_pair");
    a.label("pair_again");
    a.word(0xE1B02F9F);                             // ldrexd r2, r3, [r0]
    a.dp(ADD, 2, 2, imm(1), true);
    a.dp(ADC, 3, 3, imm(0));
    a.word(0xE1A0CF92);                             // strexd r12, r2, r3, [r0]
    a.cmp(12, imm(0));
    a.b("pair_again", NE);
    a.subs(1, 1, imm(1));
    a.b("pair_again", NE);
    a.bx(14);

    // locked(lock, counter, times): the same through a lock of the old kind, with the barriers of the ARMv6 on either side
    begin("locked");
    a.push(0x4030);
    a.mov(4, imm(0));
    a.label("locked_again");
    a.mov(3, imm(1));
    a.label("locked_wait");
    a.swp(5, 3, 0);
    a.cmp(5, imm(0));
    a.b("locked_wait", NE);
    a.mcr(4, 15, 0, 7, 10, 5);
    a.ldr(3, 1);
    a.add(3, 3, imm(1));
    a.str(3, 1);
    a.mcr(4, 15, 0, 7, 10, 5);
    a.str(4, 0);
    a.subs(2, 2, imm(1));
    a.b("locked_again", NE);
    a.pop(0x4030);
    a.bx(14);

    // lock(address, mine), unlock(address): as ARM's manual writes them for the ARMv6, with everything after the comparison under its condition
    begin("lock");
    a.label("lock_again");
    a.word(0xE1902F9F);                             // ldrex r2, [r0]
    a.cmp(2, imm(0));
    a.word(0x1320F002);                             // wfene
    a.word(0x01802F91);                             // strexeq r2, r1, [r0]
    a.dp(CMP, 0, 2, imm(0), true, EQ);
    a.b("lock_again", NE);
    a.mcr(2, 15, 0, 7, 10, 5);
    a.bx(14);
    begin("unlock");
    a.mov(1, imm(0));
    a.mcr(1, 15, 0, 7, 10, 5);
    a.str(1, 0);
    a.mcr(1, 15, 0, 7, 10, 4);
    a.word(0xE320F004);                             // sev
    a.bx(14);
    // guarded(lock, counter, times)
    begin("guarded");
    a.push(0x40F0);
    a.mov(4, reg(0));
    a.mov(5, reg(1));
    a.mov(6, reg(2));
    a.label("guarded_again");
    a.mov(0, reg(4));
    a.mov(1, imm(1));
    a.bl("lock");
    a.ldr(7, 5);
    a.add(7, 7, imm(1));
    a.str(7, 5);
    a.mov(0, reg(4));
    a.bl("unlock");
    a.subs(6, 6, imm(1));
    a.b("guarded_again", NE);
    a.pop(0x40F0);
    a.bx(14);

    // wait(flag): until somebody has written it
    begin("wait");
    a.label("wait_again");
    a.word(0xE320F002);                             // wfe
    a.ldr(1, 0);
    a.cmp(1, imm(0));
    a.b("wait_again", EQ);
    a.bx(14);

    // length(text): how libraries for the ARMv6 look for the end of a text, four bytes at a time. Adding 255 to each byte carries out of all that are not 0
    begin("length");
    a.mov(1, reg(0));
    a.dp(MVN, 2, 0, imm(0));
    a.mov(12, imm(0));
    a.label("length_again");
    a.mem(Mem::LDR, 3, 1, 4, At::Post);
    a.word(0xE6533F92);                             // uadd8 r3, r3, r2
    a.word(0xE68C3FB2);                             // sel r3, r12, r2: 255 for each byte that was 0
    a.cmp(3, imm(0));
    a.b("length_again", EQ);
    a.word(0xE6BF3F33);                             // rev r3, r3
    a.clz(3, 3);
    a.sub(1, 1, reg(0));
    a.sub(1, 1, imm(4));
    a.add(0, 1, reg(3, LSR, 3));
    a.bx(14);

    // The way an interrupt goes through a program that nests them: the return state onto the supervisor's stack, on in that mode, and back with rfe
    begin("handler");
    a.sub(14, 14, imm(4));
    a.word(0xF96D0513);                             // srsdb sp!, #0x13
    a.word(0xF10E0093);                             // cpsid i, #0x13
    a.push(0x500F);                                 // r0 to r3, r12, lr
    a.ldr_value(0, 0x00200000);
    a.ldr(1, 0);
    a.dp(ADD, 1, 1, imm(1), true);
    a.str(1, 0);
    a.word(0xE6510F91);                             // uadd8 r0, r1, r1: other flags, all of them
    a.pop(0x500F);
    a.word(0xF8BD0A00);                             // rfeia sp!
    a.pool();

    Segment s;
    s.name = "text";
    s.address = 0x00100000;
    s.execute = true;
    s.bytes = a.finish();
    s.size = s.bytes.size();
    p.segments.push_back(std::move(s));
    return p;
}

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    std::string error;
    if (save(armv6(), std::filesystem::path(argv[1]) / "armv6", &error)) return 0;
    std::fprintf(stderr, "%s\n", error.c_str());
    return 1;
}
