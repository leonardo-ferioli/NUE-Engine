// What the analysis finds of exceptions and setjmp, from the program alone: every place to resume at with its owner, every function that only a table names, and nothing in
// functions that have none of this.
#include "whole.hpp"

#include "nue_test.h"
#include "recomp/emitter.hpp"

#include <map>
#include <memory>
#include <set>

using namespace exceptions_test;
using namespace nue::legacy::x86::tool;

namespace {
using Owners = std::map<std::string, std::string>;                              // place -> function
using Places = std::map<std::string, std::set<std::string>>;                    // function -> places

struct Made {
    Guest guest;
    Unit unit;

    void analyse(bool search = false, bool data_can_run = false) {              // search: also through pointers and gaps
        unit.program = guest.program();
        unit.program.sections[1].execute = data_can_run;
        unit.options.pointers = unit.options.gaps = search;
        unit.decoder = std::make_unique<Decoder>(unit.program);
        find_functions(unit);
    }
    void call_all() {                                                           // the entry point
        guest.function("main");
        for (const std::string& s : guest.scenes) guest.call(s);
        guest.ret();
    }
    uint32_t at(const std::string& label) const { return guest.at(label); }
    std::string name(uint32_t address) const {
        for (const auto& [text, place] : guest.labels) if (place == address && text.find(".end") == std::string::npos) return text;
        char buffer[16];
        std::snprintf(buffer, sizeof(buffer), "%08X", unsigned(address));
        return buffer;
    }
    Owners owners() const {
        Owners o;
        for (const auto& [place, function] : unit.resume) o[name(place)] = name(function);
        return o;
    }
    Places places() const {
        Places p;
        for (const auto& [address, f] : unit.functions) for (const uint32_t place : f.resume) p[name(address)].insert(name(place));
        return p;
    }
    bool is(const std::string& label, Start start) const {
        const Function* f = unit.function_at(at(label));
        if (f && f->start == start) return true;
        std::printf("  %s is %s\n", label.c_str(), f ? start_name(f->start) : "no function");
        return false;
    }
    std::string text(const std::string& label) { return translate(unit, unit.functions.at(at(label))); }
    bool says(const std::string& label, const char* what) { return text(label).find(what) != std::string::npos; }
    bool translates() {
        for (const auto& [address, f] : unit.functions) translate(unit, f);
        for (const std::string& p : unit.problems) std::printf("  %s\n", p.c_str());
        return unit.problems.empty();
    }
};

bool same(const Owners& got, const Owners& want) {
    for (const auto& [place, owner] : got) {
        const auto w = want.find(place);
        if (w == want.end()) std::printf("  %s, of %s, is no place\n", place.c_str(), owner.c_str());
        else if (w->second != owner) std::printf("  %s is of %s, not of %s\n", place.c_str(), w->second.c_str(), owner.c_str());
    }
    for (const auto& [place, owner] : want) if (!got.contains(place)) std::printf("  %s was not found\n", place.c_str());
    return got == want;
}
bool same(const Places& got, const Places& want) {
    const auto say = [](const Places& all, const Places& others, const char* what) {
        for (const auto& [function, places] : all) {
            const auto o = others.find(function);
            if (o != others.end() && o->second == places) continue;
            std::printf("  %s %s", function.c_str(), what);
            for (const std::string& p : places) std::printf(" %s", p.c_str());
            std::printf("\n");
        }
    };
    say(got, want, "has");
    say(want, got, "should have");
    return got == want;
}

const Owners kOwners = {
    {"except.block", "except"}, {"order.block", "order"}, {"retry.block", "retry"}, {"recursive.block", "recursive"}, {"inside.block", "inside"},
    {"inside.inner_block", "inside.finally"}, {"divide.block", "divide"}, {"abandon.block", "abandon"}, {"deeper.block", "deeper"}, {"mixed.block", "mixed"},
    {"catches.on", "catches"}, {"again.second", "again"}, {"again.third", "again"}, {"rethrows.on", "rethrows"}, {"outside.on", "outside"}, {"rounds.next", "rounds"},
    {"nested.on", "nested"}, {"nested.inner_on", "nested.block"},
    {"jump_back.back", "jump_back"}, {"jump_once.back", "jump_once"}, {"jump_loop.back", "jump_loop"}, {"jump_far.back", "jump_far"}, {"saves.back", "saves"},
    {"mixed.back", "mixed.block"}};
const Places kPlaces = {
    {"except", {"except.block"}}, {"order", {"order.block"}}, {"retry", {"retry.block"}}, {"recursive", {"recursive.block"}}, {"divide", {"divide.block"}},
    {"inside", {"inside.block", "inside.inner_block"}}, {"inside.finally", {"inside.inner_block"}}, {"abandon", {"abandon.block"}}, {"deeper", {"deeper.block"}},
    {"mixed", {"mixed.block"}}, {"mixed.block", {"mixed.back"}},
    {"catches", {"catches.on"}}, {"again", {"again.second", "again.third"}}, {"rethrows", {"rethrows.on"}}, {"outside", {"outside.on"}}, {"rounds", {"rounds.next"}},
    {"nested", {"nested.on", "nested.inner_on"}}, {"nested.block", {"nested.inner_on"}},
    {"jump_back", {"jump_back.back"}}, {"jump_once", {"jump_once.back"}}, {"jump_loop", {"jump_loop.back"}}, {"jump_loop.back", {"jump_loop.back"}}, {"jump_far", {"jump_far.back"}},
    {"saves", {"saves.back"}}};
}  // namespace

// The three kinds of frames, each in place and through a helper, and setjmp. The tables stand one behind the other: each ends where the next begins.
TEST_CASE(whole) {
    Made m;
    write_guest(m.guest);
    m.analyse();
    CHECK(same(m.owners(), kOwners));
    CHECK(same(m.places(), kPlaces));
    for (const auto& [place, owner] : kOwners) CHECK(m.is(place, Start::Resume));
    for (const char* f : {"except.filter", "order.filter", "inside.inner_filter", "catches.block", "again.block1", "again.block2", "nested.block", "nested.inner", "thing.destroy", "thing.copy",
             "catches.handler", "nested.handler", "outside.handler", "block_handler"}) CHECK(m.is(f, Start::Pointer));
    for (const char* f : {"order.inner", "order.outer", "guarded.finally", "inside.finally", "catches.undo", "try_prologue", "catch_prologue", "state_handler"}) CHECK(m.is(f, Start::Called));
    size_t blocks = 0;
    for (const auto& [address, f] : m.unit.functions) blocks += f.funclet;
    CHECK_EQ(blocks, size_t(2));
    CHECK(m.unit.functions.at(m.at("nested.block")).funclet && m.unit.functions.at(m.at("inside.finally")).funclet);
    CHECK(m.translates());
}

// With every search on, and with the tables in a section that can run: they are data there, and nothing in it is a function.
TEST_CASE(among_code) {
    for (const bool data_can_run : {false, true}) {
        Made m;
        write_guest(m.guest);
        m.analyse(true, data_can_run);
        CHECK(same(m.owners(), kOwners));
        CHECK(same(m.places(), kPlaces));
        CHECK(m.unit.functions.lower_bound(m.guest.data.base) == m.unit.functions.end());
        for (const char* t : {"except.table", "inside.table", "nested.handler.table", "nested.handler.states", "nested.handler.tries", "nested.inner.catch", "thing.thrown", "thing.catchable"})
            CHECK_EQ(m.unit.is_data(m.at(t)), data_can_run);
        CHECK(m.translates());
    }
}

TEST_CASE(code) {
    Made m;
    write_guest(m.guest);
    m.analyse();
    // Who owns places catches those who throw to them.
    for (const char* f : {"except", "order", "nested", "jump_far", "outside"}) {
        CHECK(m.says(f, "    const X86Activation self{ctx.esp.u32};\n") && m.says(f, "    try {\n") && m.says(f, "!self.owns(e)) throw;") && m.says(f, "    x86_resume(ctx, base, resume, self);\n}\n"));
        CHECK(!m.says(f, "x86_resumed"));
    }
    char note[64];
    std::snprintf(note, sizeof(note), "x86_note_setjmp(ctx, 0x%Xu, ctx.esp.u32, self);", unsigned(m.at("jump_far.back")));
    CHECK(m.says("jump_far", note) && m.says("jump_far", "X86SetjmpScope") && !m.says("except", "X86SetjmpScope") && !m.says("except", "x86_note_setjmp"));
    // A block in another function's frame knows it by that frame.
    for (const char* f : {"nested.block", "inside.finally"}) CHECK(m.says(f, "self{ctx.esp.u32, ctx.ebp.u32, places};") && m.says(f, "    try {\n"));
    // The code of a place catches nothing, and asks for whom it calls setjmp.
    for (const char* f : {"retry.block", "rounds.next", "nested.inner_on", "jump_back.back"}) CHECK(!m.says(f, "X86Activation") && !m.says(f, "try {"));
    for (const char* f : {"jump_loop.back", "mixed.block"}) CHECK(m.says(f, "x86_resumed(ctx, ") && m.says(f, "x86_note_setjmp") && !m.says(f, "try {"));
    // The others know nothing of all this.
    for (const char* f : {"deep1", "guarded", "leap", "leaps", "block_handler", "state_handler", "try_prologue", "main", "throws", "except.filter", "catches.block"})
        for (const char* what : {"X86Activation", "try {", "catch", "x86_resume", "x86_note_setjmp"}) CHECK(!m.says(f, what));
}

// What a run found, given back as configuration, gives the same.
TEST_CASE(given_back) {
    Made m, again;
    write_guest(m.guest);
    m.analyse(true);
    write_guest(again.guest);
    for (const auto& [address, f] : m.unit.functions) {
        again.unit.options.functions[address] = 0;
        again.unit.options.found[address] = f.start;
    }
    for (const auto& [place, owner] : m.unit.resume) again.unit.options.resume.insert(place);
    again.analyse(false);
    CHECK(m.unit.functions.size() == again.unit.functions.size());
    CHECK(same(again.owners(), kOwners));
    CHECK(same(again.places(), kPlaces));
    for (const auto& [address, f] : m.unit.functions) CHECK(again.unit.function_at(address) && again.unit.function_at(address)->code == f.code && again.unit.function_at(address)->start == f.start);
    CHECK(again.translates());
}

namespace {
void calls_it(Guest& a, const std::string& name, const std::string& callee) {
    a.scene(name);
    a.push_label("buffers");
    a.call(callee);
    a.label(name + ".back");
    a.drop(1);
    a.ret();
}
}  // namespace

// setjmp is recognised by what it does: with other registers, the buffer in ecx, behind a jump. A switch of stacks looks nearly the same and is none.
TEST_CASE(setjmps) {
    Made m;
    Guest& a = m.guest;
    a.function("plain");
    a.mov(eax, mem(esp, 4));
    a.mov(mem(eax), ebx);
    a.mov(mem(eax, 4), esi);
    a.mov(mem(eax, 8), edi);
    a.mov(mem(eax, 12), ebp);
    a.lea(ecx, mem(esp, 4));
    a.mov(mem(eax, 16), ecx);
    a.mov(ecx, mem(esp));
    a.mov(mem(eax, 20), ecx);
    a.zero(eax);
    a.ret();
    a.function("in_ecx");
    a.pop(edx);
    a.mov(mem(ecx), ebx);
    a.mov(mem(ecx, 4), esp);
    a.push(edx);
    a.mov(mem(ecx, 8), ebp);
    a.mov(mem(ecx, 12), esi);
    a.mov(mem(ecx, 16), edi);
    a.mov(mem(ecx, 20), edx);
    a.zero(eax);
    a.ret();
    a.function("jumps");
    a.jmp("plain");
    a.function("switches");
    a.mov(eax, mem(esp, 4));
    a.mov(ecx, mem(esp, 8));
    a.mov(mem(eax), ebx);
    a.mov(mem(eax, 4), esi);
    a.mov(mem(eax, 8), edi);
    a.mov(mem(eax, 12), ebp);
    a.mov(mem(eax, 16), esp);
    a.mov(ebx, mem(ecx));
    a.mov(esi, mem(ecx, 4));
    a.mov(edi, mem(ecx, 8));
    a.mov(ebp, mem(ecx, 12));
    a.mov(esp, mem(ecx, 16));
    a.ret();
    a.function("changes");                                                      // the registers are not those of the caller any more
    a.mov(eax, mem(esp, 4));
    a.mov(ebx, ecx);
    a.mov(mem(eax), ebx);
    a.mov(mem(eax, 4), esi);
    a.mov(mem(eax, 8), edi);
    a.mov(mem(eax, 12), ebp);
    a.mov(mem(eax, 16), esp);
    a.mov(ecx, mem(esp));
    a.mov(mem(eax, 20), ecx);
    a.ret();
    a.function("named");
    a.ret();
    calls_it(a, "one", "plain");
    calls_it(a, "two", "in_ecx");
    calls_it(a, "three", "jumps");
    calls_it(a, "four", "switches");
    calls_it(a, "five", "changes");
    calls_it(a, "six", "named");
    m.call_all();
    m.unit.options.setjmp_functions.insert(a.at("named"));
    m.analyse();
    CHECK(same(m.owners(), Owners{{"one.back", "one"}, {"two.back", "two"}, {"three.back", "three"}, {"six.back", "six"}}));
    CHECK(m.translates());
}

// Code that was made small: the level of a __try inside a __finally block comes from a register, two ways out of a catch block share their ret, and something else stands
// between the arguments of the helper and its call.
TEST_CASE(small_code) {
    Made m;
    Guest& a = m.guest;
    add_block_handler(a);
    add_state_handler(a);
    a.scene("one");
    a.push(uint32_t(8));
    a.push_label("one.table");
    a.mov(edx, ecx);
    a.call("try_prologue");
    a.level(0);
    a.level(kNone);
    a.jmp("one.end");
    a.label("one.finally");
    a.push(uint32_t(1));
    a.pop(eax);
    a.mov(mem(ebp, -4), eax);
    a.level(kNone);
    a.ret();
    a.filter("one.filter", 1);
    a.except_block("one.block");
    a.ret();
    a.label("one.end");
    a.call("try_epilogue");
    a.ret();
    a.scope_table("one.table", {{kNone, nullptr, "one.finally"}, {kNone, "one.filter", "one.block"}});
    a.scene("two");
    a.catch_prologue("two.handler", 1);
    a.level(0);
    a.level(kNone);
    a.jmp("two.first");
    a.label("two.block");
    a.push(esi);
    a.test(eax, eax);
    a.mov_eax("two.first");
    a.jcc(kZero, "two.ret");
    a.mov_eax("two.second");
    a.jmp("two.ret");
    a.raw({0x90});
    a.label("two.ret");
    a.pop(esi);
    a.ret();
    a.label("two.second");
    a.inc(edx);
    a.label("two.first");
    a.catch_epilogue();
    a.states("two.handler", {{kNone, nullptr}, {kNone, nullptr}}, {{0, 0, 1, 0, "two.block"}});
    m.call_all();
    m.analyse();
    CHECK(same(m.owners(), Owners{{"one.block", "one.finally"}, {"two.first", "two"}, {"two.second", "two"}}));
    CHECK(same(m.places(), Places{{"one", {"one.block"}}, {"one.finally", {"one.block"}}, {"two", {"two.first", "two.second"}}}));
    CHECK(m.translates());
}

// Numbers that look like tables make neither functions nor places.
TEST_CASE(refused) {
    Made m;
    Guest& a = m.guest;
    a.function("state_handler");
    a.mov(eax, imm(1));
    a.ret();
    const auto function = [&](const std::string& name) {
        a.scene(name);
        a.catch_prologue(name + ".handler", 1);
        a.catch_epilogue();
        a.label(name + ".block");
        a.go_on_at(name + ".on");
        a.label(name + ".on");
        a.catch_epilogue();
    };
    function("next");                                                           // a state behind the last one
    a.states("next.handler", {{7, nullptr}, {kNone, nullptr}}, {{0, 0, 1, 0, "next.block"}});
    function("order");                                                          // the catch blocks end before the try does
    a.states("order.handler", {{kNone, nullptr}, {kNone, nullptr}, {kNone, nullptr}}, {{0, 2, 1, 0, "order.block"}});
    function("outside");                                                        // more states in the try than there are
    a.states("outside.handler", {{kNone, nullptr}, {kNone, nullptr}}, {{0, 0, 2, 0, "outside.block"}});
    function("elsewhere");                                                      // the block is no code
    a.states("elsewhere.handler", {{kNone, nullptr}, {kNone, nullptr}}, {{0, 0, 1, 0, "total"}});
    function("good");
    a.states("good.handler", {{kNone, nullptr}, {kNone, nullptr}}, {{0, 0, 1, 0, "good.block"}});
    a.scene("magic");
    a.mov(eax, imm(a.data.here()));
    a.push(a.data.here());
    a.pop(ecx);
    a.ret();
    a.data.word(0x19930520);
    for (int n = 0; n < 7; ++n) a.data.word(0x10101010);
    a.scene("levels");                                                          // a frame whose table names a level inside itself
    a.try_prologue("levels.table", 0);
    a.try_epilogue();
    a.except_block("levels.block");
    a.try_epilogue();
    a.scope_table("levels.table", {{0, "levels.block", "levels.block"}});
    a.function("block_handler");
    a.mov(eax, imm(1));
    a.ret();
    m.call_all();
    m.analyse();
    CHECK(same(m.owners(), Owners{{"good.on", "good"}}));
    for (const char* f : {"next.block", "next.on", "order.block", "outside.block", "elsewhere.block", "levels.block"}) CHECK(!m.unit.functions.contains(m.at(f)));
    CHECK(m.is("good.block", Start::Pointer));
    CHECK(m.translates());
}

// Places that only the configuration names go to the function whose body leads there, to the one that shares the code behind them, or to the one they stand behind.
TEST_CASE(configured) {
    Made m;
    Guest& a = m.guest;
    a.scene("leads");
    a.mov(eax, imm(1));
    a.label("leads.place");
    a.add(eax, imm(2));
    a.ret();
    a.scene("shares");
    a.mov(eax, imm(1));
    a.jmp("shares.last");
    a.label("shares.block");
    a.mov(eax, imm(5));
    a.label("shares.last");
    a.inc(eax);
    a.ret();
    a.scene("stands");
    a.mov(eax, imm(1));
    a.ret();
    a.label("stands.block");
    a.mov(eax, imm(9));
    a.ret();
    m.call_all();
    for (const char* p : {"leads.place", "shares.block", "stands.block"}) m.unit.options.resume.insert(a.at(p));
    m.unit.options.functions[a.at("stands.block")] = 0;                         // also named as a function: it is a place all the same
    m.analyse();
    CHECK(same(m.owners(), Owners{{"leads.place", "leads"}, {"shares.block", "shares"}, {"stands.block", "stands"}}));
    CHECK(m.is("stands.block", Start::Resume));
    CHECK(m.translates());

    Made wrong;
    wrong.guest.scene("leads");
    wrong.guest.ret();
    wrong.call_all();
    wrong.unit.options.resume.insert(0x70000000);
    wrong.analyse();
    CHECK(wrong.unit.problems.size() == 1 && wrong.unit.problems[0].find("70000000") == 0);
}

TEST_MAIN_BEGIN
    RUN(whole);
    RUN(among_code);
    RUN(code);
    RUN(given_back);
    RUN(setjmps);
    RUN(small_code);
    RUN(refused);
    RUN(configured);
TEST_MAIN_END
