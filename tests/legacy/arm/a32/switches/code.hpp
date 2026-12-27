// A function for each way that compilers and people write a switch, in both states. The same code is analysed (test_a32_analysis_switches.cpp) and recompiled and run
// (guest.cpp, run.cpp): what the analysis says is held against labels, and what runs against the answers. No options help: every table has to be found.
//
// Every function takes the number in r0 and gives back 10 for the first case, 20 for the second, and 99 when there is none, unless its line says otherwise. The helpers that
// read a table behind a call are written here from what such helpers do; they are not those of a compiler.
#pragma once
#include "a32_asm.hpp"
#include "nue_legacy/arm/program.hpp"

#include <functional>
#include <utility>

namespace switch_test {
using namespace arm_test;
using nue::legacy::arm::Isa;

enum class Outside { Gives99, Stops, HasCase };              // what a number without a case does
struct Form {
    std::string name;
    uint32_t key = 0;                   // of the function
    uint32_t jump = 0;                  // the address of the instruction that is the switch
    std::vector<uint32_t> targets;      // keys, in the order of the table
    uint32_t low = 0;                   // the first number that has a case
    std::vector<uint32_t> answers;      // from `low` on. 0xFFFFFFFF: the table has a hole there, and the guest stops
    Outside outside = Outside::Gives99;
};
struct Switches {
    nue::legacy::arm::Program program;
    std::vector<Form> forms;
};

class Maker {
public:
    explicit Maker(Isa isa) : a(0x08000000), isa_(isa) {}
    A32Asm a;

    // A function: its body says where the jump is, and names the labels of the table.
    void arm(const std::string& name, uint32_t low, std::vector<uint32_t> answers, Outside outside, const std::function<void()>& body) { form(name, false, low, std::move(answers), outside, body); }
    void thumb(const std::string& name, uint32_t low, std::vector<uint32_t> answers, Outside outside, const std::function<void()>& body) { form(name, true, low, std::move(answers), outside, body); }
    void jump() { forms_.back().jump = a.here(); }
    void to(const std::vector<std::string>& labels) { for (const std::string& l : labels) targets_.push_back({forms_.size() - 1, own(l)}); }
    std::string own(const std::string& label) const { return forms_.back().name + "." + label; }

    // ---- ARM
    void cases(int count = 4) {                                     // 8 bytes each
        for (int k = 0; k < count; ++k) { a.label(own(std::to_string(k))); a.mov(0, imm(uint32_t(10 * (k + 1)))); a.bx(14); }
    }
    void other() { a.label(own("d")); a.mov(0, imm(99)); a.bx(14); }
    void words(int count = 4) { for (int k = 0; k < count; ++k) a.word_of(own(std::to_string(k))); }
    void load_pc(uint32_t index, Cond c) { jump(); a.mem(Mem::LDR, 15, 15, reg(index, LSL, 2), At::Offset, true, c); }
    void add_pc(uint32_t index, uint32_t shift, Cond c) { jump(); a.dp(ADD, 15, 15, reg(index, LSL, shift), false, c); }

    // ---- Thumb
    void t_cases(int count = 4) { for (int k = 0; k < count; ++k) { a.label(own(std::to_string(k))); a.t_mov(0, uint32_t(10 * (k + 1))); a.t_bx(14); } }      // 4 bytes each
    void t_other() { a.label(own("d")); a.t_mov(0, 99); a.t_bx(14); }
    void t_framed_cases(int count = 4) {                            // the same, with an epilogue for all of them: 4 bytes each
        for (int k = 0; k < count; ++k) { a.label(own(std::to_string(k))); a.t_mov(0, uint32_t(10 * (k + 1))); a.t_b(own("end")); }
        a.label(own("d"));
        a.t_mov(0, 99);
        a.label(own("end"));
        a.t_pop(0x10, false);
        a.t_pop(0x02, false);
        a.t_bx(1);
    }

    Switches finish() {
        Switches s;
        s.program.name = isa_ == Isa::V4T ? "switches4" : "switches5";
        s.program.isa = isa_;
        nue::legacy::arm::Segment segment;
        segment.name = "code";
        segment.address = 0x08000000;
        segment.execute = true;
        segment.bytes = a.finish();
        segment.size = segment.bytes.size();
        s.program.segments.push_back(std::move(segment));
        for (const auto& [form, label] : targets_) forms_[form].targets.push_back(a.address(label) | (forms_[form].key & 1));
        for (const Form& f : forms_) s.program.functions.push_back({f.key, 0, f.name, false});
        s.forms = std::move(forms_);
        return s;
    }

private:
    void form(const std::string& name, bool thumb, uint32_t low, std::vector<uint32_t> answers, Outside outside, const std::function<void()>& body) {
        a.pool();
        a.align(4);
        Form f;
        f.name = name;
        f.low = low;
        f.answers = std::move(answers);
        f.outside = outside;
        forms_.push_back(std::move(f));
        forms_.back().key = a.here() | uint32_t(thumb);
        body();
    }
    Isa isa_;
    std::vector<Form> forms_;
    std::vector<std::pair<size_t, std::string>> targets_;
};

inline void arm_forms(Maker& m) {
    A32Asm& a = m.a;
    const std::vector<uint32_t> four{10, 20, 30, 40};
    const std::vector<std::string> all{"0", "1", "2", "3"};
    m.arm("words", 0, four, Outside::Gives99, [&] {                             // ARM's compilers, Metrowerks and GCC: ldrls pc, [pc, r0, lsl #2]
        a.cmp(0, imm(3));
        m.load_pc(0, LS);
        a.b(m.own("d"));
        m.words();
        m.cases();
        m.other();
        m.to(all);
    });
    m.arm("below", 0, four, Outside::Gives99, [&] {                             // cmp r0, #4; ldrcc: the count itself, and not the last number
        a.cmp(0, imm(4));
        m.load_pc(0, CC);
        a.b(m.own("d"));
        m.words();
        m.cases();
        m.other();
        m.to(all);
    });
    m.arm("spilled", 0, four, Outside::Gives99, [&] {                           // the number lies on the stack between the comparison and the jump
        a.push(0x4010);
        a.sub(13, 13, imm(8));
        a.str(0, 13, 4);
        a.cmp(0, imm(3));
        a.b(m.own("d"), HI);
        a.mov(0, imm(0));
        a.ldr(1, 13, 4);
        m.load_pc(1, AL);
        a.nop();
        m.words();
        for (int k = 0; k < 4; ++k) { a.label(m.own(std::to_string(k))); a.mov(0, imm(uint32_t(10 * (k + 1)))); a.b(m.own("end")); }
        a.label(m.own("d"));
        a.mov(0, imm(99));
        a.label(m.own("end"));
        a.add(13, 13, imm(8));
        a.pop(0x4010);
        a.bx(14);
        m.to(all);
    });
    m.arm("branches", 0, four, Outside::Gives99, [&] {                          // addls pc, pc, r0, lsl #2: the table is a row of branches
        a.cmp(0, imm(3));
        m.add_pc(0, 2, LS);
        a.b(m.own("d"));
        for (int k = 0; k < 4; ++k) { a.label(m.own("row" + std::to_string(k))); a.b(m.own(std::to_string(k))); }
        m.cases();
        m.other();
        m.to({"row0", "row1", "row2", "row3"});
    });
    m.arm("signed_number", 0, four, Outside::Gives99, [&] {                     // the upper bound first, then the lower one
        a.cmp(0, imm(3));
        a.b(m.own("d"), GT);
        a.cmp(0, imm(0));
        m.add_pc(0, 2, GE);
        a.b(m.own("d"));
        for (int k = 0; k < 4; ++k) { a.label(m.own("row" + std::to_string(k))); a.b(m.own(std::to_string(k))); }
        m.cases();
        m.other();
        m.to({"row0", "row1", "row2", "row3"});
    });
    m.arm("from_three", 3, four, Outside::Gives99, [&] {                        // the cases begin at 3
        a.sub(1, 0, imm(3));
        a.cmp(1, imm(3));
        m.load_pc(1, LS);
        a.b(m.own("d"));
        m.words();
        m.cases();
        m.other();
        m.to(all);
    });
    m.arm("from_two_by_sign", 2, four, Outside::Gives99, [&] {                  // compared before the subtraction, whose sign is the lower bound
        a.cmp(0, imm(5));
        a.b(m.own("d"), GT);
        a.subs(1, 0, imm(2));
        m.add_pc(1, 2, PL);
        a.b(m.own("d"));
        for (int k = 0; k < 4; ++k) { a.label(m.own("row" + std::to_string(k))); a.b(m.own(std::to_string(k))); }
        m.cases();
        m.other();
        m.to({"row0", "row1", "row2", "row3"});
    });
    m.arm("hoisted", 0, four, Outside::Gives99, [&] {                           // the comparison is of another register, further up, and other work lies between
        a.cmp(0, imm(3));
        a.mov(12, reg(0));
        a.mov(2, imm(7));
        a.b(m.own("d"), HI);
        a.mov(0, imm(0));
        a.cmp(2, imm(100));
        a.b(m.own("go"), NE);
        a.nop();
        a.label(m.own("go"));
        m.load_pc(12, AL);
        a.b(m.own("d"));
        m.words();
        m.cases();
        m.other();
        m.to(all);
    });
    m.arm("halfwords", 0, four, Outside::Gives99, [&] {                         // offsets of 16 bits behind the jump, from what pc reads as there
        a.cmp(0, imm(3));
        a.b(m.own("d"), HI);
        a.add(1, 15, reg(0, LSL, 1));
        a.ldrh(1, 1, 4);
        m.jump();
        a.add(15, 15, reg(1));
        for (uint32_t k = 0; k < 4; ++k) a.half(4 + 8 * k);
        m.cases();
        m.other();
        m.to(all);
    });
    m.arm("own_offsets", 0, {10, 20, 0xFFFFFFFF, 40}, Outside::Gives99, [&] {   // offsets from the table itself, and one number without a case
        a.cmp(0, imm(3));
        a.b(m.own("d"), HI);
        a.adr(3, m.own("table"));
        a.mem(Mem::LDR, 1, 3, reg(0, LSL, 2));
        m.jump();
        a.add(15, 3, reg(1));
        a.label(m.own("table"));
        for (uint32_t k = 0; k < 4; ++k) a.word(k == 2 ? 0 : 16 + 8 * k);
        m.cases();
        m.other();
        m.to({"0", "1", "3"});
    });
    m.arm("signed_bytes", 0, four, Outside::Gives99, [&] {                      // GCC's -O2: words from pc, one of them backwards. Case 3 lies before the start
        a.b(m.own("start"));
        a.label(m.own("3"));
        a.mov(0, imm(40));
        a.bx(14);
        a.label(m.own("start"));
        a.cmp(0, imm(3));
        a.b(m.own("d"), HI);
        a.adr(3, m.own("table"));
        a.mem(Mem::LDRSB, 1, 3, reg(0));
        m.add_pc(1, 2, AL);
        const uint32_t from = a.here() + 4;
        a.nop();
        m.cases(3);
        m.other();
        a.label(m.own("table"));
        a.word(0x00040200u | ((a.address(m.own("3")) - from) >> 2 & 0xFF) << 24);
        m.to(all);
    });
    m.arm("masked", 0, four, Outside::HasCase, [&] {                           // no comparison: a number of two bits
        a.and_(1, 0, imm(3));
        m.load_pc(1, AL);
        a.nop();
        m.words();
        m.cases();
        m.to(all);
    });
    m.arm("two_tables", 0, {10, 20, 20, 30, 40, 10}, Outside::Gives99, [&] {    // bytes that choose a word
        a.cmp(0, imm(5));
        a.b(m.own("d"), HI);
        a.adr(3, m.own("bytes"));
        a.ldrb(1, 3, 0);                                            // a load before, so that r1 is not new
        a.mem(Mem::LDRB, 1, 3, reg(0));
        m.load_pc(1, AL);
        a.nop();
        m.words();
        a.label(m.own("bytes"));
        for (const uint32_t b : {0x02010100u, 0x00000003u}) a.word(b);
        m.cases();
        m.other();
        m.to({"0", "1", "1", "2", "3", "0"});
    });
    m.arm("words_bx", 0, four, Outside::Gives99, [&] {                          // through a register
        a.cmp(0, imm(3));
        a.b(m.own("d"), HI);
        a.adr(3, m.own("table"));
        a.mem(Mem::LDR, 3, 3, reg(0, LSL, 2));
        m.jump();
        a.bx(3);
        a.label(m.own("table"));
        m.words();
        m.cases();
        m.other();
        m.to(all);
    });
    m.arm("unrolled", 0, {0, 1, 2, 3, 4}, Outside::Stops, [&] {              // into the middle of a loop that was written out: r0 additions
        a.dp(RSB, 3, 0, imm(4));
        a.mov(0, imm(0));
        m.add_pc(3, 2, AL);
        a.nop();
        for (int k = 0; k < 4; ++k) { a.label(m.own("add" + std::to_string(k))); a.add(0, 0, imm(1)); }
        a.label(m.own("end"));
        a.bx(14);
        m.to({"add0", "add1", "add2", "add3", "end"});
    });
    m.arm("pairs", 0, four, Outside::Stops, [&] {                            // steps of two instructions, each with its way out
        m.add_pc(0, 3, AL);
        a.nop();
        m.cases();
        a.word(0);                                                  // andeq r0, r0, r0: no pair begins here
        m.to(all);
    });
}

inline void thumb_forms(Maker& m) {
    A32Asm& a = m.a;
    const std::vector<uint32_t> four{10, 20, 30, 40};
    const std::vector<std::string> all{"0", "1", "2", "3"};
    m.thumb("t_words", 0, four, Outside::Gives99, [&] {                         // GCC on the Game Boy Advance
        a.t_cmp(0, 3);
        a.t_b(m.own("d"), HI);
        a.t_lsl(0, 0, 2);
        a.t_ldr_lit(1, m.own("pointer"));
        a.t_add3(0, 0, 1);
        a.t_ldr(0, 0);
        m.jump();
        a.t_mov_any(15, 0);
        a.align(4);
        a.label(m.own("pointer"));
        a.word_of(m.own("table"));
        a.label(m.own("table"));
        m.words();
        m.t_cases();
        m.t_other();
        m.to(all);
    });
    for (const bool shifted : {false, true}) m.thumb(shifted ? "t_halfwords_2" : "t_halfwords_0", 0, four, Outside::Gives99, [&] {     // Metrowerks, at both alignments
        if (shifted) a.t_mov_any(8, 8);
        a.t_cmp(0, 3);
        a.t_b(m.own("d"), HI);
        a.t_add3(0, 0, 0);
        a.t_add_any(0, 15);
        a.t_mem(Mem::LDRH, 0, 0, 6);
        a.t_lsl(0, 0, 16);
        a.t_asr(0, 0, 16);
        m.jump();
        a.t_add_any(15, 0);
        for (uint32_t k = 0; k < 4; ++k) a.half(6 + 4 * k);
        m.t_cases();
        m.t_other();
        m.to(all);
    });
    m.thumb("t_halfwords_bx", 0, four, Outside::Gives99, [&] {                  // the sum made in a register, with the bit of the state in the table
        a.t_cmp(0, 3);
        a.t_b(m.own("d"), HI);
        a.t_add3(0, 0, 0);
        a.t_add_any(0, 15);
        a.t_mem(Mem::LDRH, 0, 0, 8);
        a.t_lsl(0, 0, 16);
        a.t_asr(0, 0, 16);
        a.t_add_any(0, 15);
        m.jump();
        a.t_bx(0);
        for (uint32_t k = 0; k < 4; ++k) a.half(9 + 4 * k);
        m.t_cases();
        m.t_other();
        m.to(all);
    });
    m.thumb("t_bound_in_a_literal", 0, four, Outside::Gives99, [&] {            // a bound that is too large for cmp stands in the pool
        a.t_ldr_lit(1, m.own("bound"));
        a.t_alu(Alu::CMP, 0, 1);
        a.t_b(m.own("d"), HI);
        a.t_lsl(0, 0, 2);
        a.t_adr(1, m.own("table"));
        a.t_mem(Mem::LDR, 0, 1, reg(0));
        m.jump();
        a.t_mov_any(15, 0);
        a.align(4);
        a.label(m.own("bound"));
        a.word(3);
        a.label(m.own("table"));
        m.words();
        m.t_cases();
        m.t_other();
        m.to(all);
    });
    m.thumb("t_from_minus_two", 0xFFFFFFFE, four, Outside::Gives99, [&] {       // clang: the first case is moved to 0, and unsigned bytes count halfwords
        a.t_add3i(1, 0, 2);
        a.t_cmp(1, 3);
        a.t_b(m.own("d"), HI);
        a.t_add_any(1, 15);
        a.t_mem(Mem::LDRB, 1, 1, 4);
        a.t_lsl(1, 1, 1);
        m.jump();
        a.t_add_any(15, 1);
        for (uint32_t k = 0; k < 4; k += 2) a.half((1 + 2 * k) | (3 + 2 * k) << 8);
        m.t_cases();
        m.t_other();
        m.to(all);
    });
    m.thumb("t_bytes", 0, four, Outside::Gives99, [&] {                         // the same with bytes, and a copy of the number
        a.t_cmp(0, 3);
        a.t_b(m.own("d"), HI);
        a.t_add3i(1, 0, 0);
        a.t_add_any(1, 15);
        a.t_mem(Mem::LDRB, 1, 1, 6);
        a.t_lsl(1, 1, 24);
        a.t_asr(1, 1, 24);
        m.jump();
        a.t_add_any(15, 1);
        for (uint32_t k = 0; k < 4; k += 2) a.half((2 + 4 * k) | (6 + 4 * k) << 8);
        m.t_cases();
        m.t_other();
        m.to(all);
    });
    m.thumb("t_far_default", 0, four, Outside::Gives99, [&] {                   // bls ok; bl default: a branch that was too far for b. Nobody reads the lr that it leaves
        a.t_push(0x10, true);
        a.t_cmp(0, 3);
        a.t_b(m.own("ok"), LS);
        a.t_bl(m.own("d"));
        a.label(m.own("ok"));
        a.t_add3(0, 0, 0);
        a.t_add_any(0, 15);
        a.t_mem(Mem::LDRH, 0, 0, 6);
        a.t_lsl(0, 0, 16);
        a.t_asr(0, 0, 16);
        m.jump();
        a.t_add_any(15, 0);
        for (uint32_t k = 0; k < 4; ++k) a.half(6 + 4 * k);
        m.t_framed_cases();
        m.to(all);
    });
    m.thumb("t_call_bytes", 0, four, Outside::Gives99, [&] {                    // a helper that reads bytes behind the call, in halfwords from there
        a.t_push(0x10, true);
        a.t_cmp(0, 3);
        a.t_b(m.own("d"), HI);
        m.jump();
        a.t_bl("case_bytes");
        for (uint32_t k = 0; k < 4; k += 2) a.half((2 + 2 * k) | (4 + 2 * k) << 8);
        m.t_framed_cases();
        m.to(all);
    });
    m.thumb("t_call_halfwords", 0, four, Outside::Gives99, [&] {                // signed halfwords, in bytes
        a.t_push(0x10, true);
        a.t_cmp(0, 3);
        a.t_b(m.own("d"), HI);
        m.jump();
        a.t_bl("case_halfwords");
        for (uint32_t k = 0; k < 4; ++k) a.half(8 + 4 * k);
        m.t_framed_cases();
        m.to(all);
    });
    m.thumb("t_call_words", 0, four, Outside::Gives99, [&] {                    // words behind the filler, from where they begin. The helper leaves through its stack
        a.t_push(0x10, true);
        a.t_cmp(0, 3);
        a.t_b(m.own("d"), HI);
        m.jump();
        a.t_bl("case_words");
        a.align(4);
        for (uint32_t k = 0; k < 4; ++k) a.word((16 + 4 * k) | 1);
        m.t_framed_cases();
        m.to(all);
    });
    m.thumb("t_call_counted", 0, four, Outside::Gives99, [&] {                  // the count, a byte for each case and one for the rest stand behind the call: ARM's compiler
        a.t_push(0x10, true);
        a.t_add3i(3, 0, 0);
        m.jump();
        a.t_bl("switch_counted");
        for (const uint32_t two : {0x0304u, 0x0705u, 0x0B09u}) a.half(two);
        m.t_framed_cases();
        m.to({"0", "1", "2", "3", "d"});
    });

    a.align(4);
    a.label("case_bytes");
    a.t_push(0x06, false);
    a.t_mov_any(1, 14);
    a.t_sub(1, 1);                                                  // without the bit of the state
    a.t_mem(Mem::LDRB, 2, 1, reg(0));
    a.t_add3(2, 2, 2);
    a.t_mov_any(1, 14);
    a.t_add3(1, 1, 2);
    a.t_mov_any(14, 1);
    a.t_pop(0x06, false);
    a.t_bx(14);
    a.align(4);
    a.label("case_halfwords");
    a.t_mov_any(1, 14);
    a.t_lsr(1, 1, 1);
    a.t_lsl(1, 1, 1);
    a.t_lsl(0, 0, 1);
    a.t_mem(Mem::LDRSH, 1, 1, reg(0));
    a.t_add_any(14, 1);
    a.t_bx(14);
    a.align(4);
    a.label("case_words");
    a.t_push(0x03, false);
    a.t_mov_any(1, 14);
    a.t_add(1, 2);
    a.t_lsr(1, 1, 2);
    a.t_lsl(1, 1, 2);
    a.t_lsl(0, 0, 2);
    a.t_mem(Mem::LDR, 0, 1, reg(0));
    a.t_add3(0, 0, 1);
    a.t_str_sp(0, 4);
    a.t_pop(0x01, true);
    a.align(4);
    a.label("switch_counted");                                      // Thumb, and ARM code behind it
    a.t_bx(15);
    a.half(0x46C0);
    a.mem(Mem::LDRB, 12, 14, -1);
    a.cmp(3, reg(12));
    a.mem(Mem::LDRB, 3, 14, reg(3), At::Offset, true, CC);
    a.mem(Mem::LDRB, 3, 14, reg(12), At::Offset, true, CS);
    a.add(12, 14, reg(3, LSL, 1));
    a.bx(12);
}

inline Switches switches(Isa isa) {
    Maker m(isa);
    arm_forms(m);
    thumb_forms(m);
    return m.finish();
}

}  // namespace switch_test
