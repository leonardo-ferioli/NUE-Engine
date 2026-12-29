// What a program does to its console: both views of memory, registers, the graphics pipe, the locked cache, the time base.
#include "guest_asm.hpp"
#include "nue_legacy/ppc/program.hpp"

#include <cstdio>

using namespace nue::legacy::ppc;
using namespace nue::legacy::ppc::test;

namespace {
// The same 64 bytes in stores of every width. The address of the pipe is `offset`(at), and in r6 for the pair, whose offset is short. r3: ten words, f1: a pair.
std::vector<Word> send(std::vector<Word> begin, int at, int offset) {
    for (const Word& w : {li(5, 0x98), i(Op::stb, 5, offset, at), li(5, 3), i(Op::sth, 5, offset, at), i(Op::stfs, 1, offset, at), i(Op::stfd, 1, offset, at), i(Op::psq_st, 1, 0, 6, 0, 0),
             li(5, 0x61), i(Op::stb, 5, offset, at), li(5, 10), mtctr(5), i(Op::addi, 3, 3, -4), i(Op::lwzu, 5, 4, 3), i(Op::stw, 5, offset, at), bdnz(-2), blr()})
        begin.push_back(w);
    return begin;
}
}  // namespace

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    Code c(Cpu::Gekko, 0x80003100);
    // u32 views(u32* cached, u32* uncached): a word through one, a byte of it changed through the other, and read back through the first
    c.function("views", {lis(5, 0x1122), i(Op::ori, 5, 5, 0x3344), i(Op::stw, 5, 0, 4), i(Op::lbz, 6, 1, 3), i(Op::stb, 6, 3, 3), i(Op::lwz, 3, 0, 4), blr()});
    // u32 registers(base): a read-modify of 16 bits, 32 bits at once, 8 bits, and one read
    c.function("registers", {i(Op::lhz, 5, 0x0A, 3), i(Op::ori, 5, 5, 0x0800), i(Op::sth, 5, 0x0C, 3), lis(6, 0x0102), i(Op::ori, 6, 6, 0x0304), i(Op::stw, 6, 0x20, 3), li(7, 0x7F),
        i(Op::stb, 7, 0x31, 3), i(Op::lwz, 3, 0x40, 3), blr()});
    // void send(words): the recompiler sees that these stores go to the pipe      void send_to(words, address): here it does not
    c.function("send", send({lis(4, 0xCC01), i(Op::addi, 6, 4, -0x8000)}, 4, -0x8000));
    c.function("send_to", send({mr(6, 4)}, 4, 0));
    // u32 locked(physical, u32 value): a line of the locked cache cleared, written, copied to memory, and read
    c.function("locked", {lis(5, 0xE000), i(Op::ori, 5, 5, 0x0100), i(Op::dcbz_l, 0, 5), i(Op::stw, 4, 8, 5), i(Op::mtspr, 922, 3), i(Op::ori, 6, 5, 0x06), i(Op::mtspr, 923, 6),
        i(Op::lwz, 3, 8, 5), blr()});
    // void set_time(high, low), u64 time(): as every program does it
    c.function("set_time", {li(5, 0), i(Op::mtspr, 284, 5), i(Op::mtspr, 285, 3), i(Op::mtspr, 284, 4), blr()});
    c.function("time", {i(Op::mftb, 3, 269), i(Op::mftb, 4, 268), i(Op::mftb, 5, 269), i(Op::cmpl, 0, 0, 3, 5), bne(-4), blr()});
    // u32 until(low): turns in a loop until the low half of the time has passed `low`, and counts the turns
    c.function("until", {li(6, 0), i(Op::addi, 6, 6, 1), i(Op::mftb, 5, 268), i(Op::cmpl, 0, 0, 5, 3), bc_to(12, 0, -3), mr(3, 6), blr()});

    const Program p = c.program(c.address("views"), 0x80010000, {0x10000001, 0x20000002, 0x30000003, 0x40000004, 0x50000005, 0x60000006, 0x70000007, 0x80000008, 0x90000009, 0xA000000A}, 0x100);
    std::string error;
    if (save(p, std::filesystem::path(argv[1]) / "program", &error)) return 0;
    std::fprintf(stderr, "%s\n", error.c_str());
    return 1;
}
