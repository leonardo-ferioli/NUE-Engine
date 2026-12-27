// Where control goes: calls that do not come back, int3 with more behind it, tail calls, sizes that the configuration gives, addresses that a run of the game saw, functions
// that the port replaces.
#include "analysis/program.hpp"

#include <filesystem>
#include <fstream>

using namespace analysis_test;

namespace {
constexpr uint32_t kExit = 0x30000, kLog = 0x30004;                             // slots of imports: one that does not come back, one that does
void with_imports(Made& m) {
    m.data.word(0);
    m.data.word(0);
    m.unit.program.imports.push_back({kExit, "test:exit", false, false});
    m.unit.program.imports.push_back({kLog, "test:log", false, true});
}
void configure(Made& m, Names functions) { for (const char* f : functions) m.unit.program.functions.push_back(m.at(f)); }
std::vector<uint32_t> list(const std::set<uint32_t>& s) { return std::vector<uint32_t>(s.begin(), s.end()); }
std::vector<uint32_t> sorted(std::vector<uint32_t> v) { std::sort(v.begin(), v.end()); return v; }
}  // namespace

// exit() ends in the import, abort() in exit(), fail() in abort() on both its ways, stop() jumps to abort(), spin() has no way out. What stands behind calls of them is
// filling, a table, half an instruction and the next function, and nothing but these functions says so.
TEST_CASE(does_not_come_back) {
    Made m;
    with_imports(m);
    Asm& a = m.code;
    main_of(a, {});
    a.label("first");
    a.call("abort");
    a.label("first.end");
    a.word(0x90909090);                                                         // and into the next function
    a.label("second");
    a.op(ZYDIS_MNEMONIC_TEST, {eax, eax});
    a.jcc(kZero, "second.good");
    a.call("fail");
    a.label("second.table");
    a.raw({0x40, 0xFF, 0xFF, 0xFF});                                            // inc eax, and then nothing that is an instruction
    a.label("second.good");
    a.ret();
    a.label("second.end");
    a.label("third");                                                           // comes back when there is nothing to abort for
    a.op(ZYDIS_MNEMONIC_TEST, {eax, eax});
    a.jcc(kZero, "third.log");
    a.call("abort");
    a.label("third.log");
    a.call_slot(kLog);
    a.ret();
    a.label("third.end");
    a.label("fourth");
    a.call("stop");
    a.label("fourth.end");
    a.raw({0x0F});                                                              // with the bytes behind it, an instruction of MMX
    a.label("fifth");
    a.call("spin");
    a.label("fifth.end");
    a.raw({0x0F});
    a.label("exit");
    a.push(uint32_t(1));
    a.call_slot(kExit);
    a.label("exit.end");
    a.label("abort");
    a.push(uint32_t(3));
    a.call("exit");
    a.label("abort.end");
    a.label("fail");
    a.op(ZYDIS_MNEMONIC_TEST, {eax, eax});
    a.jcc(kNotZero, "abort");
    a.call_slot(kLog);
    a.call("abort");
    a.label("fail.end");
    a.label("stop");
    a.op(ZYDIS_MNEMONIC_INC, {eax});
    a.jmp("abort");
    a.label("stop.end");
    a.label("spin");
    a.op(ZYDIS_MNEMONIC_INC, {eax});
    a.jmp("spin");
    a.label("spin.end");
    configure(m, {"first", "second", "third", "fourth", "fifth"});
    m.analyse();
    CHECK(m.same("do not come back", list(m.unit.no_return), sorted(m.all({"first", "fourth", "fifth", "exit", "abort", "fail", "stop", "spin"}))));
    CHECK(m.functions({{"main", Start::Entry}, {"first", Start::Configured}, {"second", Start::Configured}, {"third", Start::Configured}, {"fourth", Start::Configured},
        {"fifth", Start::Configured}, {"exit", Start::Called}, {"abort", Start::Called}, {"fail", Start::Called}, {"stop", Start::Called}, {"spin", Start::Called}}));
    CHECK(m.body("first", {{"first", "first.end"}}));
    CHECK(m.body("second", {{"second", "second.table"}, {"second.good", "second.end"}}));
    CHECK(m.body("third", {{"third", "third.end"}}));
    CHECK(m.body("fourth", {{"fourth", "fourth.end"}}));
    CHECK(m.body("fifth", {{"fifth", "fifth.end"}}));
    CHECK(m.body("exit", {{"exit", "exit.end"}}));
    CHECK(m.body("abort", {{"abort", "abort.end"}}));
    CHECK(m.body("fail", {{"fail", "fail.end"}}));
    CHECK(m.body("stop", {{"stop", "stop.end"}}));
    CHECK(m.body("spin", {{"spin", "spin.end"}}));
    CHECK(m.says("first", "a call returned that does not return"));
    CHECK(m.translates());
}

// A function that installs an exception handler comes back through its __except block, which no jump leads to. A helper may install it.
TEST_CASE(handlers) {
    Made m;
    with_imports(m);
    Asm& a = m.code;
    main_of(a, {"guarded", "helped", "last"});
    a.label("guarded");
    a.raw({0x64, 0xA1}); a.word(0);                                             // mov eax, fs:[0]
    a.push(eax);
    a.raw({0x64, 0x89, 0x25}); a.word(0);                                       // mov fs:[0], esp
    a.call_slot(kExit);
    a.align(16);
    a.label("prologue");
    a.raw({0x64, 0xA1}); a.word(0);
    a.push(eax);
    a.raw({0x64, 0xA3}); a.word(0);                                             // mov fs:[0], eax
    a.ret();
    a.align(16);
    a.label("helped");
    a.call("prologue");
    a.call_slot(kExit);
    a.align(16);
    block(a, "last", 1);
    m.analyse();
    CHECK(m.unit.no_return.empty());
    CHECK(m.functions({{"main", Start::Entry}, {"guarded", Start::Called}, {"helped", Start::Called}, {"prologue", Start::Called}, {"last", Start::Called}}));
    CHECK(m.translates());
}

// int3 as padding, behind a call that does not come back although nothing proves it, and as a breakpoint with the rest of the function behind it.
TEST_CASE(breakpoints) {
    Made m;
    Asm& a = m.code;
    main_of(a, {"checks", "breaks", "ends", "calls"});
    a.label("checks");
    a.op(ZYDIS_MNEMONIC_TEST, {eax, eax});
    a.jcc(kNotZero, "checks.good");
    a.label("checks.stop");
    a.raw({0xCC});
    a.op(ZYDIS_MNEMONIC_XOR, {eax, eax});                                       // only the breakpoint leads here
    a.op(ZYDIS_MNEMONIC_NOT, {eax});
    a.label("checks.good");
    a.ret();
    a.label("checks.end");
    a.align(16);
    a.label("breaks");
    a.raw({0xCC, 0xC3});
    a.label("breaks.end");
    a.align(16);
    a.label("ends");
    a.op(ZYDIS_MNEMONIC_INC, {eax});
    a.raw({0xCC});
    a.label("ends.end");
    a.align(16);
    a.label("calls");
    a.op(ZYDIS_MNEMONIC_CALL, {eax});
    a.raw({0xCC});
    a.label("calls.end");
    a.op(ZYDIS_MNEMONIC_INC, {eax});
    a.ret();
    m.analyse();
    CHECK(m.same("breakpoints", list(m.unit.breakpoints), m.all({"checks.stop", "breaks"})));
    CHECK(m.body("checks", {{"checks", "checks.end"}}));
    CHECK(m.body("breaks", {{"breaks", "breaks.end"}}));
    CHECK(m.body("ends", {{"ends", "ends.end"}}));
    CHECK(m.body("calls", {{"calls", "calls.end"}}));
    CHECK(m.says("checks", "goto loc_") && !m.says("checks", "behind an int3 was not translated"));
    CHECK(m.says("ends", "behind an int3 was not translated"));
    CHECK(m.translates());
}

// Tail calls forwards and backwards, a jump to what only stands behind padding, a function whose code begins below its entry, push and ret.
TEST_CASE(tail_calls) {
    Made m;
    Asm& a = m.code;
    main_of(a, {"early", "late", "forwards", "backwards", "reaches", "middle", "pushes"});
    a.label("early");
    a.jmp("late");
    a.label("early.end");
    a.align(16);
    a.label("backwards");
    a.op(ZYDIS_MNEMONIC_TEST, {eax, eax});
    a.jcc(kZero, "early");
    a.ret();
    a.label("backwards.end");
    a.align(16);
    a.label("forwards");
    a.op(ZYDIS_MNEMONIC_INC, {eax});
    a.jmp("late");
    a.label("forwards.end");
    a.align(16);
    a.label("low");
    a.op(ZYDIS_MNEMONIC_DEC, {eax});
    a.ret();
    a.label("middle");
    a.op(ZYDIS_MNEMONIC_TEST, {eax, eax});
    a.jcc(kNotZero, "low");
    a.ret();
    a.label("middle.end");
    a.align(16);
    a.label("reaches");
    a.jmp("alone");
    a.label("reaches.end");
    a.align(16);
    block(a, "alone", 1);
    a.align(16);
    a.label("pushes");
    a.push_label("named");
    a.ret();
    a.label("pushes.end");
    a.op(ZYDIS_MNEMONIC_INC, {ecx});
    a.label("named");                                                           // nothing ends before it
    a.op(ZYDIS_MNEMONIC_INC, {eax});
    a.ret();
    a.label("named.end");
    a.align(16);
    block(a, "late", 1);
    m.analyse();
    CHECK(m.functions({{"main", Start::Entry}, {"early", Start::Called}, {"late", Start::Called}, {"forwards", Start::Called}, {"backwards", Start::Called}, {"middle", Start::Called},
        {"reaches", Start::Called}, {"alone", Start::Called}, {"pushes", Start::Called}, {"named", Start::Tail}}));
    CHECK(m.body("early", {{"early", "early.end"}}));
    CHECK(m.body("backwards", {{"backwards", "backwards.end"}}));
    CHECK(m.body("forwards", {{"forwards", "forwards.end"}}));
    CHECK(m.body("middle", {{"low", "middle.end"}}));
    CHECK(m.body("reaches", {{"reaches", "reaches.end"}}));
    CHECK(m.body("pushes", {{"pushes", "pushes.end"}}));
    CHECK(m.body("named", {{"named", "named.end"}}));
    CHECK(m.says("early", "X86_CALL(t_") && m.says("backwards", "X86_CALL(t_") && m.says("middle", "goto loc_"));
    CHECK(m.translates());
}

// A branch into the middle of an instruction: xor eax, eax; inc eax; ret are the last four bytes of a mov. Both ways are translated.
TEST_CASE(overlapping) {
    Made m;
    Asm& a = m.code;
    main_of(a, {"odd"});
    a.label("odd");
    a.op(ZYDIS_MNEMONIC_TEST, {eax, eax});
    a.jcc(kZero, "odd.inside");
    a.label("odd.mov");
    a.raw({0xB8, 0x31, 0xC0, 0x40, 0xC3});
    a.label("odd.end");
    a.ret();
    a.labels["odd.inside"] = a.at("odd.mov") + 1;
    a.labels["odd.inc"] = a.at("odd.mov") + 3;
    a.labels["odd.ret"] = a.at("odd.mov") + 4;
    a.labels["odd.jz"] = a.at("odd") + 2;
    m.analyse();
    CHECK(m.functions({{"main", Start::Entry}, {"odd", Start::Called}}));
    const Function& f = m.unit.functions.at(m.at("odd"));
    CHECK(m.same("odd", f.code, m.all({"odd", "odd.jz", "odd.mov", "odd.inside", "odd.inc", "odd.ret", "odd.end"})));
    CHECK(f.labels.contains(m.at("odd.inside")) && f.labels.contains(m.at("odd.end")));
    CHECK(m.translates());
}

// With a size a function is what it reaches of its bytes: a function that something calls in the middle does not cut it, and what it leaves to is called.
TEST_CASE(sizes) {
    for (const bool given : {false, true}) {
        Made m;
        Asm& a = m.code;
        main_of(a, {"sized", "inner"});
        a.label("sized");
        a.op(ZYDIS_MNEMONIC_INC, {eax});
        a.label("inner");
        a.op(ZYDIS_MNEMONIC_TEST, {eax, eax});
        a.jcc(kZero, "apart");
        a.label("sized.end");
        a.op(ZYDIS_MNEMONIC_NOT, {eax});
        a.ret();
        a.label("inner.end");
        a.op(ZYDIS_MNEMONIC_NOT, {ecx});
        a.label("apart");
        a.op(ZYDIS_MNEMONIC_DEC, {eax});
        a.ret();
        a.label("apart.end");
        if (given) m.unit.options.functions[a.at("sized")] = a.at("sized.end") - a.at("sized");
        m.analyse();
        if (given) {
            CHECK(m.functions({{"main", Start::Entry}, {"sized", Start::Configured}, {"inner", Start::Called}, {"sized.end", Start::Tail}, {"apart", Start::Tail}}));
            CHECK(m.body("sized", {{"sized", "sized.end"}}));
            CHECK(m.says("sized", "X86_CALL(t_"));
        } else {
            CHECK(m.functions({{"main", Start::Entry}, {"sized", Start::Called}, {"inner", Start::Called}}));
            CHECK(m.body("sized", {{"sized", "inner"}}));
        }
        CHECK(m.body("inner", {{"inner", "inner.end"}, {"apart", "apart.end"}}));            // the weak starts in it do not cut it
        CHECK(m.translates());
    }
}

// Addresses that a run called and nobody knew: a place in the middle of a loop and a function that nothing names. What is not of this program is left out.
TEST_CASE(seen) {
    const std::filesystem::path file = std::filesystem::temp_directory_path() / "nue_x86_analysis_seen.txt";
    Made m;
    Asm& a = m.code;
    main_of(a, {"loop"});
    a.label("loop");
    a.op(ZYDIS_MNEMONIC_INC, {eax});
    a.label("turn");
    a.op(ZYDIS_MNEMONIC_DEC, {ecx});
    a.jcc(kNotZero, "loop");
    a.ret();
    a.label("loop.end");
    a.align(16);
    a.op(ZYDIS_MNEMONIC_NOT, {edx});
    block(a, "secret", 1);
    {
        std::ofstream out(file);
        out << std::hex << "0x" << a.at("turn") << "\n" << a.at("secret") << "\n0x00900000\nnothing\n\n";
    }
    m.unit.options.seen = file;
    m.unit.options.gaps = false;
    m.analyse();
    std::error_code code;
    std::filesystem::remove(file, code);
    CHECK(m.functions({{"main", Start::Entry}, {"loop", Start::Called}, {"turn", Start::Seen}, {"secret", Start::Seen}}));
    CHECK(m.body("loop", {{"loop", "loop.end"}}));
    CHECK(m.body("turn", {{"turn", "loop.end"}}));                              // and goes back to the loop by a tail call
    CHECK(m.translates());
}

// What the port replaces is neither translated nor read: calls of it and jumps to it go through the table. And a function that the configuration names where there is no code.
TEST_CASE(replaced) {
    Made m;
    Asm& a = m.code;
    main_of(a, {"replaced", "jumps"});
    a.label("replaced");
    a.call("only_for_it");
    a.ret();
    a.align(16);
    a.label("jumps");
    a.jmp("replaced");
    a.label("jumps.end");
    a.align(16);
    a.op(ZYDIS_MNEMONIC_NOT, {edx});
    block(a, "only_for_it", 1);
    m.data.word(1);
    m.unit.options.host_functions.insert(a.at("replaced"));
    m.unit.options.gaps = false;
    m.unit.options.functions[m.data.base] = 0;
    m.analyse();
    CHECK(m.functions({{"main", Start::Entry}, {"jumps", Start::Called}}));
    CHECK(m.body("jumps", {{"jumps", "jumps.end"}}));
    CHECK(m.says("main", "X86_CALL_ADDRESS(0x") && m.says("jumps", "X86_CALL_ADDRESS(0x"));
    CHECK_EQ(m.unit.problems.size(), size_t(1));
    CHECK(m.unit.problems[0].find("00030000: [[function]]") == 0);
}

TEST_MAIN_BEGIN
    RUN(does_not_come_back);
    RUN(handlers);
    RUN(breakpoints);
    RUN(tail_calls);
    RUN(overlapping);
    RUN(sizes);
    RUN(seen);
    RUN(replaced);
TEST_MAIN_END
