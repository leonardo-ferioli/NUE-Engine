// Two long loops for the measurement of registers_as_locals, twice each: with paged memory for the ARM7TDMI, with flat memory for the ARM11, which also has floats.
#include "a32_asm.hpp"
#include "nue_legacy/arm/program.hpp"

#include <cstdio>

using namespace arm_test;
using namespace nue::legacy::arm;

static uint32_t vfp(uint32_t op, uint32_t d, uint32_t n, uint32_t m) { return op | (d & 1) << 22 | (n >> 1) << 16 | (d >> 1) << 12 | (n & 1) << 7 | (m & 1) << 5 | m >> 1; }       // of sd, sn, sm
static uint32_t vldr(uint32_t d, uint32_t rn, uint32_t offset) { return 0xED900A00 | (d & 1) << 22 | rn << 16 | (d >> 1) << 12 | offset / 4; }
static constexpr uint32_t kMul = 0xEE200A00, kAdd = 0xEE300A00;

static Program program(const std::string& name, Isa isa) {
    A32Asm a(0x08000000);
    // integer(const uint32_t words[256], passes): speed.cpp has it in C++. 7 instructions for a word
    a.label("integer");
    a.push(0x40F0);                                 // r4 to r7, lr
    a.mov(4, reg(0));
    a.mov(2, imm(0));
    a.mov(7, imm(0));
    a.label("pass");
    a.mov(5, reg(4));
    a.mov(6, imm(256));
    a.label("word");
    a.mem(Mem::LDR, 3, 5, 4, At::Post);
    a.dp(EOR, 2, 2, reg(3));
    a.dp(ADD, 2, 2, reg(2, LSL, 5));
    a.dp(EOR, 2, 2, reg(2, LSR, 7));
    a.dp(ADD, 7, 7, reg(2));
    a.subs(6, 6, imm(1));
    a.b("word", NE);
    a.subs(1, 1, imm(1));
    a.b("pass", NE);
    a.dp(ADD, 0, 2, reg(7));
    a.pop(0x40F0);
    a.bx(14);
    if (isa == Isa::V6K) {
        // floats(const float list[256], passes). 9 instructions for two of them
        a.label("floats");
        a.mov(2, imm(0));
        a.word(0xEE000A10 | 2 << 12);               // vmov s0, r2
        a.word(0xEE020A10 | 2 << 12);               // vmov s4, r2
        a.label("float_pass");
        a.mov(3, reg(0));
        a.mov(12, imm(128));
        a.label("two");
        a.word(vldr(1, 3, 0));
        a.word(vldr(2, 3, 4));
        a.word(vfp(kMul, 3, 1, 2));
        a.word(vfp(kAdd, 0, 0, 3));
        a.word(vfp(kMul, 5, 3, 1));
        a.word(vfp(kAdd, 4, 4, 5));
        a.add(3, 3, imm(8));
        a.subs(12, 12, imm(1));
        a.b("two", NE);
        a.subs(1, 1, imm(1));
        a.b("float_pass", NE);
        a.word(vfp(kAdd, 0, 0, 4));
        a.word(0xEE100A10);                         // vmov r0, s0
        a.bx(14);
    }
    Program p;
    p.name = name;
    p.isa = isa;
    p.functions.push_back({a.address("integer"), 0, "integer", false});
    if (isa == Isa::V6K) p.functions.push_back({a.address("floats"), 0, "floats", false});
    Segment s;
    s.name = "text";
    s.address = 0x08000000;
    s.execute = true;
    s.bytes = a.finish();
    s.size = s.bytes.size();
    p.segments.push_back(std::move(s));
    return p;
}

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    std::string error;
    for (const auto& [name, isa] : {std::pair{"pages", Isa::V4T}, std::pair{"flat", Isa::V6K}}) for (const char* const kept : {"", "_locals"})
        if (!save(program(std::string(name) + kept, isa), std::filesystem::path(argv[1]) / (std::string(name) + kept), &error)) return std::fprintf(stderr, "%s\n", error.c_str()), 1;
    return 0;
}
