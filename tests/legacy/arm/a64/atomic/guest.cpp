// Functions that several threads run on the same memory: counters by every kind of atomic instruction, a lock, and what two threads may see of each other.
#include "a64_asm.hpp"
#include "nue_legacy/arm/program.hpp"

#include <cstdio>

using namespace arm_test;
using namespace nue::legacy::arm;

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    A64Asm a(0x1000);
    std::vector<const char*> names;
    const auto function = [&](const char* name) { a.label(name); names.push_back(name); };
    const auto again = [&](const char* to, uint32_t count) { a.subs(count, count, 1); a.b_cond(to, 1); a.ret(); };

    // ---- count_...(memory, times): the counter goes up by one, `times` times
    function("count_exclusive");
    a.label("exclusive");
    a.ldaxr(2, 0);
    a.add(2, 2, 1);
    a.stlxr(3, 2, 0);
    a.cbnz(3, "exclusive");
    again("exclusive", 1);
    function("count_exclusive_plain");                                      // the unordered forms with a barrier on each side, as compilers did it before ARMv8
    a.label("plain");
    a.word(0xD5033BBF);                                                     // dmb ish
    a.ldxr(2, 0);
    a.add(2, 2, 1);
    a.stxr(3, 2, 0);
    a.cbnz(3, "plain");
    a.word(0xD5033BBF);
    again("plain", 1);
    function("count_add");
    a.movz(2, 1);
    a.label("add");
    a.word(0xF8E20003);                                                     // ldaddal x2, x3, [x0]
    again("add", 1);
    function("count_add_plain");
    a.movz(2, 1);
    a.label("add_plain");
    a.word(0xF822001F);                                                     // stadd x2, [x0]
    again("add_plain", 1);
    function("count_pair");                                                 // the second half goes up by two
    a.label("pair");
    a.word(0xC87F8C02);                                                     // ldaxp x2, x3, [x0]
    a.add(2, 2, 1);
    a.add(3, 3, 2);
    a.word(0xC8248C02);                                                     // stlxp w4, x2, x3, [x0]
    a.cbnz(4, "pair");
    again("pair", 1);
    function("count_swap_pair");
    a.ldp(2, 3, 0, 0);
    a.label("swap_pair");
    a.mov(4, 2);
    a.mov(5, 3);
    a.add(6, 2, 1);
    a.add(7, 3, 2);
    a.word(0x4862FC06);                                                     // caspal x2, x3, x6, x7, [x0]
    a.cmp(2, 4);
    a.word(0xFA450060);                                                     // ccmp x3, x5, #0, eq
    a.b_cond("swap_pair", 1);
    a.mov(2, 6);
    a.mov(3, 7);
    again("swap_pair", 1);
    function("count_byte");
    a.label("byte");
    a.word(0x085FFC02);                                                     // ldaxrb w2, [x0]
    a.add(2, 2, 1);
    a.word(0x0803FC02);                                                     // stlxrb w3, w2, [x0]
    a.cbnz(3, "byte");
    again("byte", 1);

    // ---- count_locked(lock, counter, times): the counter itself with plain loads and stores
    function("count_locked");
    a.movz(4, 1);
    a.label("take");
    a.ldaxr(3, 0);
    a.cbnz(3, "busy");
    a.stxr(5, 4, 0);
    a.cbnz(5, "take");
    a.ldr(3, 1);
    a.add(3, 3, 1);
    a.str(3, 1);
    a.stlr(31, 0);
    again("take", 2);
    a.label("busy");
    a.word(0xD5033F5F);                                                     // clrex
    a.word(0xD503203F);                                                     // yield
    a.b("take");

    // ---- Dekker: try_count(mine, other, counter): 1 when nobody else was in there
    function("try_count");
    a.movz(3, 1);
    a.stlr(3, 0);
    a.ldar(4, 1);
    a.cbnz(4, "try_not");
    a.ldr(4, 2);
    a.add(4, 4, 1);
    a.str(4, 2);
    a.label("try_not");
    a.stlr(31, 0);
    a.word(0xEB1F009F);                                                     // cmp x4, xzr: x4 is the other's 1, or the counter
    a.mov(0, 4);
    a.ret();
    // ---- announce(mine, other): say that I am here, look whether the other is. Two threads cannot both see nobody
    function("announce");
    a.movz(2, 1);
    a.stlr(2, 0);
    a.ldar(0, 1);
    a.ret();
    function("announce_barrier");
    a.movz(2, 1);
    a.str(2, 0);
    a.word(0xD5033BBF);                                                     // dmb ish
    a.ldr(0, 1);
    a.ret();
    function("announce_plain");                                             // the same without the order: here two threads do see nobody, now and then
    a.movz(2, 1);
    a.str(2, 0);
    a.ldr(0, 1);
    a.ret();
    // ---- publish(data, flag, value), look(data, flag): who sees the flag sees the data
    function("publish");
    a.str(2, 0);
    a.stlr(2, 1);
    a.ret();
    function("look");
    a.word(0xF8BFC022);                                                     // ldapr x2, [x1]
    a.ldr(0, 0);
    a.mov(1, 2);
    a.ret();
    function("publish_barrier");
    a.str(2, 0);
    a.word(0xD5033ABF);                                                     // dmb ishst
    a.str(2, 1);
    a.ret();
    function("look_barrier");
    a.ldr(2, 1);
    a.word(0xD50339BF);                                                     // dmb ishld
    a.ldr(0, 0);
    a.mov(1, 2);
    a.ret();

    function("wait");                                                       // until somebody writes there
    a.label("wait_again");
    a.ldr(1, 0);
    a.cbnz(1, "wait_end");
    a.word(0xD503205F);                                                     // wfe
    a.b("wait_again");
    a.label("wait_end");
    a.mov(0, 1);
    a.ret();
    a.label("end");

    Program p;
    p.name = "guest";
    p.isa = Isa::A64;
    p.relocatable = true;
    for (size_t i = 0; i < names.size(); ++i) p.functions.push_back({a.offset(names[i]), a.offset(i + 1 < names.size() ? names[i + 1] : "end") - a.offset(names[i]), names[i], false});
    Segment s;
    s.name = ".text";
    s.execute = true;
    s.bytes.resize(0x1000);
    const std::vector<uint8_t> words = a.finish();
    s.bytes.insert(s.bytes.end(), words.begin(), words.end());
    s.size = 0x2000;
    p.segments.push_back(std::move(s));
    std::string error;
    if (save(p, std::filesystem::path(argv[1]) / "guest", &error)) return 0;
    std::fprintf(stderr, "%s\n", error.c_str());
    return 1;
}
