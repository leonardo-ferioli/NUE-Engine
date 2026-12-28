// A guest whose analysis is written by hand: each function has the ways, switches and resume points that the comment says.
#include "a64/emit/writer.hpp"
#include "a64_asm.hpp"

#include <cstdio>

using namespace arm_test;
using namespace nue::legacy::arm;
using namespace nue::legacy::arm::tool;
using a64::Way;

struct Maker {
    A64Asm a{0x1000};
    a64::Analysis analysis;
    std::set<uint64_t> no_return;
    a64::CodeFunction* now = nullptr;

    a64::CodeFunction& function(const std::string& name) {
        close();
        a.label(name);
        now = &analysis.functions[a.here()];
        now->offset = a.here();
        now->name = "ways_" + name;
        return *now;
    }
    void close() { if (now) now->size = a.here() - now->offset; }
    void ret(Way way = Way::Return, uint32_t n = 30) { now->ways[a.here()] = way; a.ret(n); }
    void br(Way way, uint32_t n) { now->ways[a.here()] = way; a.br(n); }
    void resume(const std::string& name) { a.label(name); now->resumes.insert(a.here()); }
    void enter(int32_t frame = 64) { a.stp_pre(29, 30, 31, -frame); a.stp(19, 20, 31, 16); }
    void leave(int32_t frame = 64) { a.ldp(19, 20, 31, 16); a.ldp_post(29, 30, 31, frame); }
};

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    Maker m;
    A64Asm& a = m.a;
    a.place("slot", 0x3000);                                        // the import that the stub goes through

    m.function("twice");
    a.add_reg(0, 0, 0);
    m.ret();

    // ---- returns
    m.function("maybe");                                            // maybe(0): a br that returns. maybe(1): the same br goes to `twice`
    a.mov(9, 30);
    a.movz(1, 21);
    a.cbz(0, "maybe_go");
    a.adr(9, "twice");
    a.label("maybe_go");
    a.mov(0, 1);
    m.br(Way::ReturnOrGo, 9);
    m.function("liar");                                             // comes back somewhere else: with A64_CHECK_RETURNS its caller notices
    a.add(9, 30, 4);
    m.ret(Way::Return, 9);
    m.function("asks_liar");
    m.enter();
    a.bl("liar");
    m.leave();
    m.ret();
    m.function("falls");                                            // on into the next function
    a.add(0, 0, 5);
    m.function("fallen");
    a.add_lsl(0, 0, 0, 1);
    m.ret();
    m.function("twice_unless_zero");                                // a jump out of the function under a condition
    a.cbnz(0, "twice");
    a.movz(0, 99);
    m.ret();

    // ---- a jump table: 0 to 2 in the function, 3 the function `twice`, 4 what the analysis did not see
    a64::CodeFunction& table = m.function("table");
    a.mov(11, 0);
    a.adr(9, "table_offsets");
    a.word(0xB8AB792A);                                             // ldrsw x10, [x9, x11, lsl #2]
    a.add_reg(9, 9, 10);
    const uint32_t jump = a.here();
    m.br(Way::Switch, 9);
    for (int i = 0; i < 3; ++i) {
        a.label("table" + std::to_string(i));
        a.movz(0, 10 + i);
        if (i != 1) m.ret();                                        // 1 goes on into 2
    }
    table.switches[jump] = {a.offset("table0"), a.offset("table1"), a.offset("table2"), a.offset("twice")};
    a.label("table_offsets");
    for (const char* to : {"table0", "table1", "table2", "twice", "maybe"}) a.word(a.offset(to) - a.offset("table_offsets"));

    // ---- a call with a word behind it
    m.function("reader");
    a.ldr_w(0, 30, 0);
    a.add(30, 30, 4);
    m.ret();
    a64::CodeFunction& over = m.function("over_word");
    m.enter();
    over.after_word.insert(a.here());
    a.bl("reader");
    a.word(0x00C0FFEE);
    a.add(0, 0, 1);
    m.leave();
    m.ret();

    // ---- an import
    m.function("stub");
    m.analysis.stubs[a.offset("stub")] = "something";
    a.adrp(16, "slot");
    a.ldr_page(17, 16, "slot");
    a.add_page(16, 16, "slot");
    m.br(Way::Jump, 17);
    m.function("calls_import");
    m.enter();
    a.bl("stub");
    a.add(0, 0, 1);
    m.leave();
    m.ret();
    m.function("goes_to_import");
    a.b("stub");

    // ---- a callee that does not come back; behind the call stands whatever the linker put there
    m.function("dies");
    a.svc(9);
    m.ret();
    m.no_return.insert(a.offset("dies"));
    m.function("asks_to_die");
    a.bl("dies");
    a.word(0xC4001234);

    // ---- a loop that only somebody else ends
    a64::CodeFunction& waits = m.function("waits");
    a.label("waits_again");
    a.ldar(1, 0);
    waits.spins.insert(a.here());
    a.cbz(1, "waits_again");
    a.mov(0, 1);
    m.ret();

    // ---- setjmp and longjmp, with a buffer of three words: x29, x30, sp
    m.function("setjmp");
    a.stp(29, 30, 0, 0);
    a.add(9, 31, 0);
    a.str(9, 0, 16);
    a.movz(0, 0);
    m.ret();
    m.function("longjmp");
    a.ldp(29, 30, 0, 0);
    a.ldr(9, 0, 16);
    a.add(31, 9, 0);
    a.mov(0, 1);
    m.ret(Way::Go);
    m.no_return.insert(a.offset("longjmp"));
    m.function("dive");                                             // dive(buffer, depth, host): at the bottom longjmp(buffer, 5); on the way every call goes through `host`
    m.enter();
    a.cbz(1, "dive_bottom");
    a.sub(1, 1, 1);
    a.blr(2);
    m.leave();
    m.ret();
    a.label("dive_bottom");
    a.movz(1, 5);
    a.bl("longjmp");
    m.function("catches");                                          // catches(depth, host): 105
    m.enter(128);
    a.str(0, 31, 32);
    a.str(1, 31, 40);
    a.add(0, 31, 48);
    a.bl("setjmp");
    m.resume("catches_back");
    a.cbnz(0, "catches_caught");
    a.add(0, 31, 48);
    a.ldr(1, 31, 32);
    a.ldr(2, 31, 40);
    a.bl("dive");
    a.movz(0, 0);
    a.b("catches_end");
    a.label("catches_caught");
    a.add(0, 0, 100);
    a.label("catches_end");
    m.leave(128);
    m.ret();
    m.function("nest");                                             // nest(level, buffer or 0): every activation calls setjmp, the last one goes back to the first: 1000 + its level
    m.enter();
    a.mov(19, 0);
    a.mov(20, 1);
    a.str(0, 31, 56);
    a.cbnz(1, "nest_inner");
    a.add(20, 31, 32);
    a.label("nest_inner");
    a.add(0, 31, 32);
    a.bl("setjmp");
    m.resume("nest_back");
    a.cbnz(0, "nest_landed");
    a.cbz(19, "nest_bottom");
    a.sub(0, 19, 1);
    a.mov(1, 20);
    a.bl("nest");
    a.b("nest_end");
    a.label("nest_bottom");
    a.mov(0, 20);
    a.movz(1, 7);
    a.bl("longjmp");
    a.label("nest_landed");
    a.ldr(0, 31, 56);
    a.add(0, 0, 1000);
    a.label("nest_end");
    m.leave();
    m.ret();
    m.function("flat");                                             // the same in a function that leaves sp alone: flat(buffer of four words): 8
    a.str(30, 0, 24);
    a.mov(19, 0);
    a.bl("setjmp");
    m.resume("flat_back");
    a.cbnz(0, "flat_caught");
    a.mov(0, 19);
    a.movz(1, 7);
    a.bl("longjmp");
    a.label("flat_caught");
    a.add(0, 0, 1);
    a.ldr(30, 19, 24);
    m.ret();
    m.function("jumps_to_itself");                                  // the longjmp is in the function that called setjmp: jumps_to_itself(n): counts to n
    m.enter();
    a.mov(19, 0);
    a.str(0, 31, 56);
    a.movz(20, 0);
    a.add(0, 31, 32);
    a.bl("setjmp");
    m.resume("jumps_back");
    a.add(20, 20, 1);
    a.cmp(20, 19);
    a.b_cond("jumps_end", 0);
    a.ldp(29, 30, 31, 32);
    a.ldr(9, 31, 48);
    a.add(31, 9, 0);
    m.br(Way::Jump, 30);
    a.label("jumps_end");
    a.mov(0, 20);
    m.leave();
    m.ret();
    a64::CodeFunction& guarded = m.function("guarded_tails");       // ways out of a function with a resume point: 0 to `twice` by name, 1 through a pointer, 2 by its table to `fallen`
    a.mov(3, 0);
    a.mov(0, 1);
    a.cbz(3, "twice");
    a.cmp(3, 2);                                                    // x2 is 1
    a.b_cond("guarded_table", 1);
    a.adr(4, "twice");
    m.br(Way::Jump, 4);
    a.label("guarded_table");
    a.adr(4, "fallen");
    guarded.switches[a.here()] = {a.offset("fallen")};
    m.br(Way::Switch, 4);
    m.resume("guarded_back");
    m.ret();
    m.function("end");
    m.ret();
    m.close();

    Unit unit;
    unit.options.out = argv[1];
    unit.options.check_returns = true;
    unit.options.no_return = m.no_return;
    Program& p = unit.program;
    p.name = "ways";
    p.isa = Isa::A64;
    p.relocatable = true;
    Segment text;
    text.name = ".text";
    text.execute = true;
    text.bytes.resize(0x1000);
    const std::vector<uint8_t> words = a.finish();
    text.bytes.insert(text.bytes.end(), words.begin(), words.end());
    text.size = 0x3000;
    if (text.bytes.size() > text.size) return std::fprintf(stderr, "too much code\n"), 1;
    p.segments.push_back(std::move(text));
    Segment data;
    data.name = ".data";
    data.address = 0x3000;
    data.size = 0x1000;
    data.write = true;
    data.bytes.resize(8);
    p.segments.push_back(std::move(data));
    p.imports.push_back({0x3000, "", "something", false, false});
    std::string error;
    for (const auto& [offset, f] : m.analysis.functions) p.functions.push_back({offset, f.size, f.name, false});
    if (!save(p, std::filesystem::path(argv[1]) / "guest", &error)) return std::fprintf(stderr, "%s\n", error.c_str()), 1;

    const a64::Image image(p);
    const a64::Facts facts(p);
    for (const auto& [offset, f] : m.analysis.functions) a64::emit(unit, image, m.analysis, f, &facts);
    for (const std::string& problem : unit.problems) std::fprintf(stderr, "%s\n", problem.c_str());
    if (!unit.problems.empty()) return 1;
    if (!write_files(unit, &error)) return std::fprintf(stderr, "%s\n", error.c_str()), 1;
    return 0;
}
