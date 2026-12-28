// Two programs: "guest", with a function for each of cases.inc at kFirst and the ones below written by hand; and "bad", which the recompiler has to refuse.
#include "a64_asm.hpp"
#include "a64/scalar/cases.hpp"
#include "nue_legacy/arm/a64/context.h"
#include "nue_legacy/arm/program.hpp"

#include <cstdio>

using namespace arm_test;
using namespace nue::legacy::arm;

static constexpr uint32_t kHand = 0x10000, kText = 0x12000, kConstants = 0x81000, kWritable = 0x90000;

static void hand_written(A64Asm& a) {
    a.place("constant", kConstants);                                        // 8 bytes; behind them a pointer to `twice`, a pointer to `constant`, a negative word
    a.place("pointer", kConstants + 8);
    a.place("counter", kWritable);
    a.place("table", kWritable + 16);                                       // pointers to twice, thrice

    // ---- calls
    a.label("twice");
    a.add_reg(0, 0, 0);
    a.ret();
    a.label("thrice");
    a.add_lsl(0, 0, 0, 1);
    a.ret();
    a.label("fib");
    a.stp_pre(29, 30, 31, -32);
    a.stp(19, 20, 31, 16);
    a.mov(19, 0);
    a.subs(31, 19, 2);
    a.b_cond("fib_small", 3);
    a.sub(0, 19, 1);
    a.bl("fib");
    a.mov(20, 0);
    a.sub(0, 19, 2);
    a.bl("fib");
    a.add_reg(0, 0, 20);
    a.b("fib_end");
    a.label("fib_small");
    a.mov(0, 19);
    a.label("fib_end");
    a.ldp(19, 20, 31, 16);
    a.ldp_post(29, 30, 31, 32);
    a.ret();
    a.label("even");                                                        // with `odd`: calls in place of returns, as deep as the number
    a.cbz(0, "even_yes");
    a.sub(0, 0, 1);
    a.b("odd");
    a.label("even_yes");
    a.movz(0, 1);
    a.ret();
    a.label("odd");
    a.cbz(0, "odd_no");
    a.sub(0, 0, 1);
    a.b("even");
    a.label("odd_no");
    a.ret();
    a.label("hop");                                                         // the same through a pointer: hop(count, &hop)
    a.cbz(0, "hop_end");
    a.sub(0, 0, 1);
    a.br(1);
    a.label("hop_end");
    a.movz(0, 7);
    a.ret();
    a.label("pick");                                                        // table[x1](x0)
    a.stp_pre(29, 30, 31, -16);
    a.adrp(8, "table");
    a.add_page(8, 8, "table");
    a.ldr_index(8, 8, 1);
    a.blr(8);
    a.add(0, 0, 1);
    a.ldp_post(29, 30, 31, 16);
    a.ret();
    a.label("pick_last");                                                   // as its last call
    a.adrp(8, "table");
    a.add_page(8, 8, "table");
    a.ldr_index(8, 8, 1);
    a.br(8);

    // ---- returns
    a.label("by_x9");                                                       // the way back kept in a register
    a.mov(9, 30);
    a.bl("twice");
    a.add(0, 0, 1);
    a.ret(9);
    a.label("sign");                                                        // -1, 0, 1
    a.cbz(0, "sign_end");
    a.b_test(0, 63, true, "sign_minus");
    a.movz(0, 1);
    a.ret();
    a.label("sign_minus");
    a.word(0x92800000);                                                     // mov x0, #-1
    a.label("sign_end");
    a.ret();

    // ---- flags
    a.label("add128");
    a.adds_reg(0, 0, 2);
    a.adc(1, 1, 3);
    a.ret();
    a.label("conditions");                                                  // bit n: condition n holds for x0 against x1
    a.movz(2, 0);
    a.cmp(0, 1);
    for (uint32_t cond = 0; cond < 14; ++cond) { a.cset(3, cond); a.add_lsl(2, 2, 3, cond); }
    a.mov(0, 2);
    a.ret();
    a.label("branches");                                                    // the same by branches
    a.movz(2, 0);
    a.movz(3, 1);
    a.cmp(0, 1);
    for (uint32_t cond = 0; cond < 14; ++cond) {
        const std::string past = "past" + std::to_string(cond);
        a.b_cond(past, cond ^ 1);
        a.add_lsl(2, 2, 3, cond);
        a.label(past);
    }
    a.mov(0, 2);
    a.ret();
    a.label("bits");                                                        // how many of the bits 0, 31, 32 and 63 are set, by tbz and tbnz
    a.movz(1, 0);
    for (const uint32_t bit : {0u, 31u, 32u, 63u}) {
        const std::string past = "bit" + std::to_string(bit);
        a.b_test(0, bit, false, past);
        a.add(1, 1, 1);
        a.label(past);
        a.b_test(0, bit, true, past + "_set");
        a.sub(1, 1, 0);
        a.label(past + "_set");
    }
    a.mov(0, 1);
    a.ret();

    // ---- addresses
    a.label("constant_value");
    a.adrp(8, "constant");
    a.ldr_page(0, 8, "constant");
    a.ret();
    a.label("pointer_value");
    a.adrp(8, "pointer");
    a.ldr_page(0, 8, "pointer");
    a.ret();
    a.label("negative_value");
    a.adrp(8, "constant");
    a.add_page(8, 8, "constant");
    a.word(0xB9801900);                                                     // ldrsw x0, [x8, #24]
    a.ret();
    a.label("through_pointer");
    a.stp_pre(29, 30, 31, -16);
    a.adrp(8, "constant");
    a.add_page(8, 8, "constant");
    a.ldr(9, 8, 8);
    a.blr(9);
    a.ldp_post(29, 30, 31, 16);
    a.ret();
    a.label("own_address");
    a.adr(0, "own_address");
    a.ret();
    a.label("counter_address");
    a.adrp(0, "counter");
    a.add_page(0, 0, "counter");
    a.ret();
    a.label("count_up");
    a.adrp(8, "counter");
    a.add_page(9, 8, "counter");
    a.ldr_page(0, 8, "counter");
    a.add(0, 0, 1);
    a.str(0, 9);
    a.ldr_page(1, 8, "counter");
    a.add_reg(0, 0, 1);
    a.ret();
    a.label("literal");
    a.ldr_lit(0, "pool");
    a.ret();
    a.label("pool");
    a.word(0x89ABCDEF);
    a.word(0x01234567);

    // ---- the processor's own registers, and what leaves the guest
    const auto there_and_back = [&](const char* name, uint32_t which) { a.label(name); a.msr(which, 0); a.movz(0, 0); a.mrs(0, which); a.ret(); };
    there_and_back("thread", kTpidrEl0);
    there_and_back("flags", kNzcv);
    there_and_back("control", kFpcr);
    there_and_back("status", kFpsr);
    there_and_back("other", 0xDE87);
    a.label("clock");
    a.mrs(0, kCntpctEl0);
    a.mrs(1, kCntfrqEl0);
    a.mrs(2, kCntvctEl0);
    a.ret();
    a.label("caches");
    a.mrs(0, kCtrEl0);
    a.mrs(1, kDczidEl0);
    a.ret();
    a.label("hints");
    for (const uint32_t w : {0xD503201Fu, 0xD503203Fu, 0xD503205Fu, 0xD503207Fu, 0xD503209Fu, 0xD50320BFu, 0xD503245Fu, 0xD5033BBFu, 0xD50339BFu, 0xD5033ABFu, 0xD5033F9Fu, 0xD5033FDFu, 0xD5033F5Fu}) a.word(w);
    for (const uint32_t w : {0xD50B7A20u, 0xD50B7B20u, 0xD50B7E20u, 0xD50B7520u}) a.word(w);         // dc cvac, cvau, civac, ic ivau of x0
    a.ret();
    a.label("breakpoint");
    a.word(0xD4200000 | 0x1234 << 5);
    a.label("undefined");
    a.word(0x10);
    a.label("kernel_only");
    a.word(0xD5087620);                                                     // dc ivac, x0
    a.ret();
    a.label("reservation");                                                 // a system call ends it: the store does not happen
    a.ldaxr(2, 1);
    a.svc(5);
    a.stlxr(0, 1, 1);
    a.ret();
    a.label("end");
}

static Segment segment(const char* name, uint32_t address, uint32_t size, std::vector<uint8_t> bytes, bool execute, bool write) {
    Segment s;
    s.name = name;
    s.address = address;
    s.size = size;
    s.execute = execute;
    s.write = write;
    s.bytes = std::move(bytes);
    return s;
}
static void put(std::vector<uint8_t>& to, uint64_t v, uint32_t bytes) { for (uint32_t i = 0; i < bytes; ++i) to.push_back(uint8_t(v >> (8 * i))); }

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    const std::filesystem::path folder = argv[1];
    std::string error;

    Program p;
    p.name = "guest";
    p.isa = Isa::A64;
    p.relocatable = true;
    p.id = {6, 4};
    std::vector<uint8_t> text(a64_cases::kFirst);
    for (const a64_cases::Case& c : a64_cases::kCases) {
        const uint32_t count = a64_cases::word_count(c);
        p.functions.push_back({text.size(), count * 4, "", false});
        for (uint32_t i = 0; i < count; ++i) put(text, c.words[i], 4);
    }
    if (text.size() > kHand) return std::fprintf(stderr, "the cases reach to %zx\n", text.size()), 1;
    text.resize(kHand);
    A64Asm a(kHand);
    hand_written(a);
    const std::vector<uint8_t> hand = a.finish();
    text.insert(text.end(), hand.begin(), hand.end());
    if (text.size() > kText) return std::fprintf(stderr, "the functions reach to %zx\n", text.size()), 1;
    for (const char* name : {"twice", "thrice", "fib", "even", "odd", "hop", "pick", "pick_last", "by_x9", "sign", "add128", "conditions", "branches", "bits", "constant_value", "pointer_value",
                             "negative_value", "through_pointer", "own_address", "counter_address", "count_up", "literal", "thread", "flags", "control", "status", "other", "clock", "caches", "hints",
                             "breakpoint", "undefined", "kernel_only", "reservation"}) p.functions.push_back({a.offset(name), 0, name, false});
    p.functions.push_back({a.offset("end"), 4, "end", false});              // where the last of them stops
    put(text, 0xD65F03C0, 4);
    p.segments.push_back(segment(".text", 0, kText, std::move(text), true, false));

    std::vector<uint8_t> constants(a64_cases::kDataBytes);
    a64_cases::fill_data(constants.data());
    put(constants, 0x1122334455667788, 8);
    put(constants, 0, 8);
    put(constants, 0, 8);
    put(constants, 0xFFFFFFFE, 8);
    p.segments.push_back(segment(".rodata", a64_cases::kData, 0x2000, std::move(constants), false, false));
    p.segments.push_back(segment(".data", kWritable, 0x1000, std::vector<uint8_t>(64), false, true));
    p.pointers.push_back({kConstants + 8, a.offset("twice")});
    p.pointers.push_back({kConstants + 16, kConstants});
    p.pointers.push_back({kWritable + 16, a.offset("twice")});
    p.pointers.push_back({kWritable + 24, a.offset("thrice")});
    if (!save(p, folder / "guest", &error)) return std::fprintf(stderr, "%s\n", error.c_str()), 1;

    Program bad;
    bad.name = "bad";
    bad.isa = Isa::A64;
    bad.relocatable = true;
    std::vector<uint8_t> words(0x1000);
    // cbz x0, 1010; cbz x1, 1014; ldr x1, [x1], #8; ret; two words that are nothing: one that no pattern has, and an add with a shift that is reserved
    for (const uint32_t w : {0xB4000080u, 0xB4000081u, 0xF8408421u, 0xD65F03C0u, 0xC4001234u, 0x11800000u}) put(words, w, 4);
    bad.functions.push_back({0x1000, uint32_t(words.size()) - 0x1000, "", false});
    bad.segments.push_back(segment(".text", 0, 0x2000, std::move(words), true, false));
    if (!save(bad, folder / "bad", &error)) return std::fprintf(stderr, "%s\n", error.c_str()), 1;
    return 0;
}
