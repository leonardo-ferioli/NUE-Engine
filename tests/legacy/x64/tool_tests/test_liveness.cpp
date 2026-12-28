// Which flags an instruction has to compute (src/legacy/x64/analyse/liveness.cpp), instruction by instruction on code that this file assembles.
#include "analyse/program.h"
#include "support/assembler.hpp"

#include "nue_test.h"

#include <initializer_list>
#include <string>
#include <vector>

using namespace nue::x64recomp;
using namespace nue::x64test;

namespace {

const Operand eax = gpr(32, 0), ecx = gpr(32, 1), edx = gpr(32, 2), edi = gpr(32, 7), esi = gpr(32, 6), rax = gpr(64, 0), rcx = gpr(64, 1), rdx = gpr(64, 2);

class Code : public Assembler {
public:
    Program p;

    Label function() { align(16); const Label l = here(); named_.push_back(l); return l; }
    Label compare() { return mark(ZYDIS_MNEMONIC_CMP, {edi, esi}); }
    // An instruction whose flags the test asks for.
    Label mark(ZydisMnemonic mnemonic, std::initializer_list<Operand> operands, ZydisInstructionAttributes prefixes = 0) {
        const Label l = here();
        op(mnemonic, operands, prefixes);
        return l;
    }
    void set(Condition c, unsigned r) { raw({0x0F, uint8_t(0x90 + c), uint8_t(0xC0 + r)}); }         // setcc al, cl, dl or bl
    // `slot` is one of an import from here on.
    void imported(Label slot, const char* name) {
        align(8, 0);
        bind(slot);
        p.image.imports.push_back({place(slot), "lib", "lib", name, true});
        value<uint64_t>(0);
    }

    void run() {
        finish();
        p.image.name = "t";
        p.image.memory = bytes;
        p.image.sections.push_back({".text", 0, bytes.size(), true, false, true});
        for (const Label l : named_) p.config.functions.push_back({place(l), 0});
        const bool good = analyse(p);
        CHECK(good);
        for (const std::string& text : p.problems) std::printf("    problem: %s\n", text.c_str());
    }

    uint32_t live(Label l) const {
        for (const auto& [rva, f] : p.functions)
            if (const Step* s = f.at(place(l))) return s->live_flags;
        std::printf("    no instruction at %zx\n", place(l));
        return ~0u;
    }

private:
    std::vector<Label> named_;
};

// ---- in one function

TEST_CASE(straight_code) {
    Code c;
    c.function();
    const Label add = c.mark(ZYDIS_MNEMONIC_ADD, {eax, ecx});              // only its carry is read
    const Label adc = c.mark(ZYDIS_MNEMONIC_ADC, {edx, esi});              // read by nobody
    const Label dead = c.compare();                                        // written again before anybody looks
    const Label compare = c.compare();
    c.set(kAbove, 0);
    c.set(kLess, 1);
    const Label test = c.mark(ZYDIS_MNEMONIC_TEST, {eax, eax});
    c.op(ZYDIS_MNEMONIC_LEA, {rax, mem(8, ZYDIS_REGISTER_RAX, 1)});
    c.set(kParity, 2);
    const Label last = c.mark(ZYDIS_MNEMONIC_ADD, {eax, ecx});             // dead at the return
    c.ret();
    c.run();
    CHECK_EQ(c.live(add), uint32_t(kCF));
    CHECK_EQ(c.live(adc), 0u);
    CHECK_EQ(c.live(dead), 0u);
    CHECK_EQ(c.live(compare), uint32_t(kCF | kZF | kSF | kOF));
    CHECK_EQ(c.live(test), uint32_t(kPF));
    CHECK_EQ(c.live(last), 0u);
}

TEST_CASE(ways) {
    Code c;
    c.function();
    const Label other = c.label(), end = c.label();
    const Label compare = c.compare();                                     // one way reads the carry, the other the sign and later the zero flag
    c.jump_if(kZero, other);
    c.set(kBelow, 0);
    c.ret();
    c.bind(other);
    c.set(kSign, 0);
    c.jump(end);
    c.bind(end);
    c.set(kOverflow, 1);
    c.ret();
    // a sum of many words: the carry goes round the loop, dec leaves it alone
    c.function();
    const Label clear = c.mark(ZYDIS_MNEMONIC_XOR, {eax, eax});
    const Label top = c.here();
    const Label adc = c.mark(ZYDIS_MNEMONIC_ADC, {rax, mem(8, ZYDIS_REGISTER_RSI)});
    c.op(ZYDIS_MNEMONIC_LEA, {gpr(64, 6), mem(8, ZYDIS_REGISTER_RSI, 8)});
    const Label dec = c.mark(ZYDIS_MNEMONIC_DEC, {ecx});
    c.jump_if(kNotZero, top);
    const Label after = c.mark(ZYDIS_MNEMONIC_ADC, {eax, imm(0)});
    c.ret();
    c.run();
    CHECK_EQ(c.live(compare), uint32_t(kZF | kCF | kSF | kOF));
    CHECK_EQ(c.live(clear), uint32_t(kCF));
    CHECK_EQ(c.live(adc), uint32_t(kCF));
    CHECK_EQ(c.live(dec), uint32_t(kZF));
    CHECK_EQ(c.live(after), 0u);
}

TEST_CASE(writes_that_may_not_happen) {
    Code c;
    c.function();
    const auto carry = [&](std::initializer_list<uint8_t> between) {       // cmp, an instruction, setb: whose carry is it?
        const Label l = c.compare();
        c.raw(between);
        c.set(kBelow, 0);
        return l;
    };
    const Label by_cl = carry({0xD3, 0xE2});                               // shl edx, cl: nothing if cl is 0
    const Label shift = c.mark(ZYDIS_MNEMONIC_SHR, {edx, gpr(8, 1)});
    c.set(kBelow, 0);
    const Label by_3 = carry({0xC1, 0xE2, 0x03});                          // shl edx, 3
    const Label by_32 = carry({0xC1, 0xE2, 0x20});                         // shl edx, 32: the processor makes a 0 of it
    const Label by_32_wide = carry({0x48, 0xC1, 0xE2, 0x20});              // shl rdx, 32
    const Label by_1 = carry({0xD1, 0xE2});                                // shl edx, 1
    const Label shld_cl = carry({0x0F, 0xA5, 0xC2}), shld_4 = carry({0x0F, 0xA4, 0xC2, 0x04});
    const Label rotated = carry({0xC1, 0xC2, 0x05});                       // rol edx, 5: writes the carry
    const Label through = carry({0xC1, 0xD2, 0x05});                       // rcl edx, 5: reads it
    const Label repeated = carry({0xF3, 0xA6}), once = carry({0xA6});      // repe cmpsb: nothing if rcx is 0; cmpsb
    const Label zero = c.compare();                                        // rol leaves the zero flag alone
    c.raw({0xC1, 0xC2, 0x05});
    c.set(kZero, 0);
    const Label undefined = c.compare();                                   // bsf leaves the sign undefined: nobody can want the old one
    const Label bsf = c.mark(ZYDIS_MNEMONIC_BSF, {edx, ecx});
    c.set(kSign, 0);
    const Label before = c.compare();                                      // vptest writes all six: four of them are 0 after it
    const Label vptest = c.mark(ZYDIS_MNEMONIC_VPTEST, {xmm(0), xmm(1)});
    c.set(kSign, 0);
    c.ret();
    c.run();
    for (const Label l : {by_cl, by_32, shld_cl, through, repeated}) CHECK_EQ(c.live(l), uint32_t(kCF));
    for (const Label l : {by_3, by_32_wide, by_1, shld_4, rotated, once, undefined, before}) CHECK_EQ(c.live(l), 0u);
    CHECK_EQ(c.live(shift), uint32_t(kCF));
    CHECK_EQ(c.live(zero), uint32_t(kZF));
    CHECK_EQ(c.live(bsf), uint32_t(kSF));
    CHECK_EQ(c.live(vptest), uint32_t(kSF));
}

TEST_CASE(all_at_once) {
    Code c;
    c.function();
    const Label pushed = c.compare();
    c.op(ZYDIS_MNEMONIC_PUSHFQ);
    const Label loaded = c.compare();
    c.op(ZYDIS_MNEMONIC_LAHF);
    c.op(ZYDIS_MNEMONIC_POP, {rdx});
    c.ret();
    // rdx is no place that anybody knows: whoever is there can read what it likes
    c.function();
    const Label unknown = c.compare();
    c.op(ZYDIS_MNEMONIC_JMP, {rdx});
    c.run();
    CHECK_EQ(c.live(pushed), uint32_t(kStatusFlags));
    CHECK_EQ(c.live(loaded), uint32_t(kStatusFlags) & ~uint32_t(kOF));
    CHECK_EQ(c.live(unknown), uint32_t(kStatusFlags));
}

TEST_CASE(switches) {
    for (const bool checked : {true, false}) {
        Code c;
        c.function();
        const Label table = c.label(), first = c.label(), second = c.label(), other = c.label();
        c.op(ZYDIS_MNEMONIC_MOV, {eax, mem(4, ZYDIS_REGISTER_RDX)});
        if (checked) { c.op(ZYDIS_MNEMONIC_CMP, {eax, imm(1)}); c.jump_if(kAbove, other); }
        c.op(ZYDIS_MNEMONIC_LEA, {rdx, at(8, table)});
        c.op(ZYDIS_MNEMONIC_MOVSXD, {rcx, mem(4, ZYDIS_REGISTER_RDX, 0, ZYDIS_REGISTER_RAX, 4)});
        const Label add = c.mark(ZYDIS_MNEMONIC_ADD, {rcx, rdx});
        const Label compare = c.compare();
        c.op(ZYDIS_MNEMONIC_JMP, {rcx});
        c.bind(first);
        c.set(kBelow, 0);
        c.ret();
        c.bind(second);
        c.set(kSign, 0);
        c.ret();
        c.bind(other);
        c.ret();
        c.align(4);
        c.bind(table);
        c.relative_to(first, table);
        c.relative_to(second, table);
        c.run();
        CHECK_EQ(c.live(compare), checked ? uint32_t(kCF | kSF) : uint32_t(kStatusFlags));        // without a check there can be more cases
        CHECK_EQ(c.live(add), 0u);
    }
}

// ---- between functions

TEST_CASE(calls_and_returns) {
    for (const bool dead : {true, false}) {
        Code c;
        c.p.config.flags_dead_at_calls = dead;
        const Label callee = c.function();
        const Label inside = c.mark(ZYDIS_MNEMONIC_TEST, {eax, eax});
        c.ret();
        c.function();
        const Label before = c.compare();
        c.call(callee);
        const Label indirect = c.compare();
        c.op(ZYDIS_MNEMONIC_CALL, {rax});
        c.ret();
        c.run();
        const uint32_t expected = dead ? 0u : uint32_t(kStatusFlags);
        for (const Label l : {inside, before, indirect}) CHECK_EQ(c.live(l), expected);
    }
}

// Code written by hand: an answer in the carry, an argument in it, and flags that go through a function which does not touch them.
TEST_CASE(flags_as_values) {
    Code c;
    const Label answers = c.function();
    const Label answer = c.mark(ZYDIS_MNEMONIC_CMP, {eax, ecx});
    c.ret();
    const Label tail = c.function();                                       // the caller of this one gets the same answer
    const Label nobody = c.compare();
    c.jump(answers);
    const Label takes = c.function();
    c.op(ZYDIS_MNEMONIC_SBB, {eax, eax});
    c.ret();
    const Label leaves_alone = c.function();
    c.op(ZYDIS_MNEMONIC_MOV, {eax, ecx});
    c.ret();
    c.function();
    c.call(tail);
    c.set(kBelow, 0);
    const Label argument = c.compare();
    c.call(takes);
    const Label kept = c.compare();
    c.call(leaves_alone);
    c.jump_if(kZero, takes);
    c.ret();
    c.run();
    CHECK_EQ(c.live(answer), uint32_t(kCF));
    CHECK_EQ(c.live(nobody), 0u);
    CHECK_EQ(c.live(argument), uint32_t(kCF));
    CHECK_EQ(c.live(kept), uint32_t(kZF | kCF));                           // the jump reads one, the function it goes to the other
    CHECK_EQ(c.p.function_at(c.place(takes))->entry_flags, uint32_t(kCF));
    CHECK_EQ(c.p.function_at(c.place(answers))->given_flags, uint32_t(kCF));
}

TEST_CASE(listed_functions) {
    Code c;
    const Label callee = c.function();
    const Label inside = c.compare();
    c.ret();
    c.function();
    const Label before = c.compare();
    c.call(callee);
    c.ret();
    c.p.config.flags_cross_calls.push_back(c.place(callee));
    c.run();
    CHECK_EQ(c.live(inside), uint32_t(kStatusFlags));
    CHECK_EQ(c.live(before), uint32_t(kStatusFlags));
}

TEST_CASE(jumps_out) {
    Code c;
    const Label slot = c.label(), cold = c.label();
    c.function();
    const Label branch = c.compare();                                      // the rest of the function stands elsewhere and reads what was compared here
    c.jump_if(kZero, cold);
    c.ret();
    c.function();
    const Label at_unknown = c.compare();
    c.op(ZYDIS_MNEMONIC_JMP, {rax});
    const Label virtual_call = c.function();
    c.op(ZYDIS_MNEMONIC_MOV, {rax, mem(8, ZYDIS_REGISTER_RCX)});
    c.op(ZYDIS_MNEMONIC_JMP, {mem(8, ZYDIS_REGISTER_RAX, 8)});
    c.function();
    const Label to_import = c.compare();
    c.op(ZYDIS_MNEMONIC_JMP, {at(8, slot)});
    c.function();
    const Label before = c.compare();                                      // a call to a function that ends in a jump to nobody knows where asks for nothing
    c.call(virtual_call);
    c.ret();
    const Label runs = c.function();
    const Label into = c.compare();
    const Label next = c.here();
    c.set(kParity, 0);
    c.ret();
    c.align(16);
    c.bind(cold);
    c.set(kLess, 0);
    c.ret();
    c.imported(slot, "Anything");
    c.p.config.functions.push_back({c.place(cold), 0});
    c.p.config.functions.push_back({c.place(next), 0});
    c.run();
    CHECK_EQ(c.live(branch), uint32_t(kZF | kSF | kOF));
    CHECK_EQ(c.live(at_unknown), uint32_t(kStatusFlags));
    CHECK_EQ(c.live(to_import), 0u);
    CHECK_EQ(c.live(before), 0u);
    CHECK_EQ(c.p.function_at(c.place(virtual_call))->entry_flags, uint32_t(kStatusFlags));
    CHECK_EQ(c.p.function_at(c.place(virtual_call))->call_flags, 0u);
    CHECK_EQ(c.p.function_at(c.place(runs))->steps.size(), size_t(1));
    CHECK_EQ(c.live(into), uint32_t(kPF));

    // One function alone, of an image whose other functions have not been looked at: what they read is not known.
    Program& p = c.p;
    for (auto& [rva, f] : p.functions) { f.entry_flags = kStatusFlags; f.call_flags = 0; f.given_flags = 0; }
    Function& f = *p.function_at(c.place(runs));
    compute_flag_liveness(p, f);
    CHECK_EQ(c.live(into), uint32_t(kStatusFlags));
}

// Two functions that jump to each other, and one that calls itself: it comes to an end, and the flags get round.
TEST_CASE(circles) {
    Code c;
    const Label first = c.function(), second = c.label();
    c.op(ZYDIS_MNEMONIC_MOV, {eax, ecx});
    c.jump_if(kZero, second);
    c.ret();
    const Label itself = c.function();
    const Label compare = c.compare();
    c.call(itself);
    c.jump_if(kNotZero, second);
    c.ret();
    c.align(16);
    c.bind(second);
    c.set(kSign, 0);
    c.jump(first);
    c.run();
    CHECK_EQ(c.p.function_at(c.place(first))->entry_flags, uint32_t(kZF | kSF));
    CHECK_EQ(c.p.function_at(c.place(second))->entry_flags, uint32_t(kZF | kSF));
    CHECK_EQ(c.live(compare), 0u);                                         // the function it calls, itself, compares first
}

}  // namespace

TEST_MAIN_BEGIN
    RUN(straight_code);
    RUN(ways);
    RUN(writes_that_may_not_happen);
    RUN(all_at_once);
    RUN(switches);
    RUN(calls_and_returns);
    RUN(flags_as_values);
    RUN(listed_functions);
    RUN(jumps_out);
    RUN(circles);
TEST_MAIN_END
