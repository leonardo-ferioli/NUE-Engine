// What programs do most, as a compiler for the console writes it: arithmetic on bits (crc), words in memory and branches that depend on them (sort), small functions that call each
// other (fib), and for the ARM11 single numbers of its floating-point unit (dot). Each in ARM and, but for the last, in Thumb. It lies in the memory of hand.hpp.
#include "a32_asm.hpp"
#include "nue_legacy/arm/program.hpp"

#include <cstdio>

using namespace arm_test;
using namespace nue::legacy::arm;

static Program program(const char* name, Isa isa) {
    constexpr uint32_t kBase = 0x00101000;
    A32Asm a(kBase);
    Program p;
    p.name = name;
    p.isa = isa;
    const auto begin = [&](const char* label, bool thumb) { a.pool(); a.align(4); a.label(label); p.functions.push_back({a.here() | uint32_t(thumb), 0, label, false}); };

    begin("crc", false);                            // crc(bytes, count): the CRC-32 of zlib, a bit at a time
    a.dp(MVN, 2, 0, imm(0));
    a.ldr_value(3, 0xEDB88320);
    a.label("crc_byte");
    a.mem(Mem::LDRB, 12, 0, 1, At::Post);
    a.dp(EOR, 2, 2, reg(12));
    a.mov(12, imm(8));
    a.label("crc_bit");
    a.dp(MOV, 2, 0, reg(2, LSR, 1), true);
    a.dp(EOR, 2, 2, reg(3), false, CS);
    a.subs(12, 12, imm(1));
    a.b("crc_bit", NE);
    a.subs(1, 1, imm(1));
    a.b("crc_byte", NE);
    a.dp(MVN, 0, 0, reg(2));
    a.bx(14);

    begin("sort", false);                           // sort(words, count): each to its place among those before it. Gives the address back
    a.push(0x4070);
    a.mov(2, imm(1));
    a.label("sort_next");
    a.cmp(2, reg(1));
    a.b("sort_done", CS);
    a.mem(Mem::LDR, 3, 0, reg(2, LSL, 2));
    a.mov(4, reg(2));
    a.label("sort_down");
    a.cmp(4, imm(0));
    a.b("sort_place", EQ);
    a.sub(5, 4, imm(1));
    a.mem(Mem::LDR, 6, 0, reg(5, LSL, 2));
    a.cmp(6, reg(3));
    a.b("sort_place", LS);
    a.mem(Mem::STR, 6, 0, reg(4, LSL, 2));
    a.mov(4, reg(5));
    a.b("sort_down");
    a.label("sort_place");
    a.mem(Mem::STR, 3, 0, reg(4, LSL, 2));
    a.add(2, 2, imm(1));
    a.b("sort_next");
    a.label("sort_done");
    a.pop(0x4070);
    a.bx(14);

    begin("fib", false);                            // fib(n)
    a.cmp(0, imm(2));
    a.bx(14, CC);
    a.push(0x4030);
    a.mov(4, reg(0));
    a.sub(0, 4, imm(1));
    a.bl("fib");
    a.mov(5, reg(0));
    a.sub(0, 4, imm(2));
    a.bl("fib");
    a.add(0, 0, reg(5));
    a.pop(0x4030);
    a.bx(14);

    begin("t_crc", true);
    a.t_push(0x10, true);
    a.t_mov(2, 0);
    a.t_alu(Alu::MVN, 2, 2);
    a.t_ldr_value(3, 0xEDB88320);
    a.label("t_crc_byte");
    a.t_mem(Mem::LDRB, 4, 0);
    a.t_add(0, 1);
    a.t_alu(Alu::EOR, 2, 4);
    a.t_mov(4, 8);
    a.label("t_crc_bit");
    a.t_lsr(2, 2, 1);
    a.t_b("t_crc_even", CC);
    a.t_alu(Alu::EOR, 2, 3);
    a.label("t_crc_even");
    a.t_sub(4, 1);
    a.t_b("t_crc_bit", NE);
    a.t_sub(1, 1);
    a.t_b("t_crc_byte", NE);
    a.t_alu(Alu::MVN, 0, 2);
    a.t_pop(0x10, false);
    a.t_pop(0x02, false);
    a.t_bx(1);

    begin("t_sort", true);
    a.t_push(0x70, true);
    a.t_mov(2, 4);
    a.t_lsl(1, 1, 2);
    a.label("t_sort_next");
    a.t_alu(Alu::CMP, 2, 1);
    a.t_b("t_sort_done", CS);
    a.t_mem(Mem::LDR, 3, 0, reg(2));
    a.t_lsl(4, 2, 0);
    a.label("t_sort_down");
    a.t_cmp(4, 0);
    a.t_b("t_sort_place", EQ);
    a.t_sub3i(5, 4, 4);
    a.t_mem(Mem::LDR, 6, 0, reg(5));
    a.t_alu(Alu::CMP, 6, 3);
    a.t_b("t_sort_place", LS);
    a.t_mem(Mem::STR, 6, 0, reg(4));
    a.t_lsl(4, 5, 0);
    a.t_b("t_sort_down");
    a.label("t_sort_place");
    a.t_mem(Mem::STR, 3, 0, reg(4));
    a.t_add(2, 4);
    a.t_b("t_sort_next");
    a.label("t_sort_done");
    a.t_pop(0x70, false);
    a.t_pop(0x02, false);
    a.t_bx(1);

    begin("t_fib", true);
    a.t_cmp(0, 2);
    a.t_b("t_fib_more", CS);
    a.t_bx(14);
    a.label("t_fib_more");
    a.t_push(0x30, true);
    a.t_lsl(4, 0, 0);
    a.t_sub(0, 1);
    a.t_bl("t_fib");
    a.t_lsl(5, 0, 0);
    a.t_sub3i(0, 4, 2);
    a.t_bl("t_fib");
    a.t_add3(0, 0, 5);
    a.t_pop(0x30, false);
    a.t_pop(0x02, false);
    a.t_bx(1);

    if (isa == Isa::V6K) {
        begin("dot", false);                        // dot(a, b, count): a float, in r0
        a.mov(3, imm(0));
        a.word(0xEE013A10);                         // vmov s2, r3
        a.label("dot_again");
        a.word(0xECB00A01);                         // vldmia r0!, {s0}
        a.word(0xECF10A01);                         // vldmia r1!, {s1}
        a.word(0xEE001A20);                         // vmla.f32 s2, s0, s1
        a.subs(2, 2, imm(1));
        a.b("dot_again", NE);
        a.word(0xEE110A10);                         // vmov r0, s2
        a.bx(14);
    }

    Segment s;
    s.name = "code";
    s.address = kBase;
    s.execute = true;
    s.bytes = a.finish();
    s.size = s.bytes.size();
    p.segments.push_back(std::move(s));
    return p;
}

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    const std::filesystem::path folder = argv[1];
    std::string error;
    if (save(program("speed4", Isa::V4T), folder / "speed4", &error) && save(program("speed5", Isa::V5TE), folder / "speed5", &error) &&
        save(program("speed6", Isa::V6K), folder / "speed6", &error)) return 0;
    std::fprintf(stderr, "%s\n", error.c_str());
    return 1;
}
