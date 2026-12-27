// Functions that call each other in every way that compilers and people have: what each has to give back is in run.cpp, worked out by hand.
#pragma once
#include "passes/translated.hpp"
#include "passes/two_programs.hpp"

inline constexpr uint32_t kHostApply = 0xC0000008, kHostWastes = 0xC000000C;

namespace nue::legacy::ppc::test {

class Ways {
public:
    explicit Ways(Cpu cpu) : wide_(cpu == Cpu::Cell), c_(cpu, kCode) { add_helpers(c_, cpu); }
    Program program();

private:
    // Loads and stores of a whole register, and the places of a frame of kFrame bytes: r31 lies highest.
    static constexpr int kFrame = 176;
    Word load(int r, int at, int from) const { return i(wide_ ? Op::ld : Op::lwz, r, at, from); }
    Word store(int r, int at, int to) const { return i(wide_ ? Op::std : Op::stw, r, at, to); }
    Word push(int bytes = kFrame) const { return i(wide_ ? Op::stdu : Op::stwu, 1, -bytes, 1); }
    int place(int r) const { return kFrame - (32 - r) * (wide_ ? 8 : 4); }
    int link() const { return wide_ ? 16 : 4; }

    // The body between a prologue and an epilogue that save the registers from `first` on, 32 meaning none.
    std::vector<Word> framed(int first, std::vector<Word> body) const {
        std::vector<Word> w = {mflr(0), push(), store(0, kFrame + link(), 1)};
        for (int r = 31; r >= first; --r) w.push_back(store(r, place(r), 1));
        w.insert(w.end(), body.begin(), body.end());
        for (int r = first; r < 32; ++r) w.push_back(load(r, place(r), 1));
        for (const Word& e : {load(0, kFrame + link(), 1), mtlr(0), i(Op::addi, 1, 1, kFrame), blr()}) w.push_back(e);
        return w;
    }
    void function(const char* name, const std::vector<Word>& code) { c_.function(name, code); }
    // A call of the host: a relocation says where the word goes.
    void calls_host(const char* name, const std::vector<Word>& code, size_t at, uint32_t host) {
        targets_.push_back({c_.here() + uint32_t(at) * 4, kPpcAbsolute, host, kPpcAbsolute, 10});
        function(name, code);
    }
    static Word external() { return raw(0x48000001); }
    static Word cmpwi(int field, int r, int v) { return i(Op::cmpi, field, 0, r, v); }
    static Word sum(int d, int a, int b) { return i(Op::add, d, a, b); }

    void calls();
    void by_hand();
    void frames();
    void conditions();
    void numbers();
    void system();

    const bool wide_;
    Code c_;
    std::vector<Target> targets_;
};

inline void Ways::calls() {
    c_.skip_to(0x80003200);
    // 11, 22, or what `mix` makes of (2, 6): a jump table with one label in another function
    function("choose", {li(4, 6), nop(), bctr(), li(3, 11), blr(), li(3, 22), blr(), nop(), nop()});
    function("mix", {i(Op::mulli, 3, 3, 3), sum(3, 3, 4), blr()});                                          // 0x80003224: 3 a + b
    function("step", {sum(3, 3, 4), sum(3, 3, 4), blr()});                                                  // a + 2 b
    // for (n) { s = mix(*p++, s); s = fn(s, 3); }
    function("loop_calls", framed(28, {mr(31, 3), mr(30, 4), mr(29, 5), li(28, 1),
        i(Op::lwz, 3, 0, 31), mr(4, 28), bl("mix"), mr(28, 3), mtctr(29), li(4, 3), bctrl(), mr(28, 3), i(Op::addi, 31, 31, 4), i(Op::addi, 30, 30, -1), cmpwi(0, 30, 0), bne(-11), mr(3, 28)}));
    function("fib", framed(30, {mr(31, 3), cmpwi(0, 3, 2), bc_to(12, 0, 8), i(Op::addi, 3, 31, -1), bl("fib"), mr(30, 3), i(Op::addi, 3, 31, -2), bl("fib"), sum(3, 3, 30), nop()}));
    function("tail_by_name", {i(Op::addi, 3, 3, 1), li(4, 9), b("mix")});
    function("tail_by_pointer", {mr(4, 3), mtctr(5), li(3, 7), bctr()});
    function("hands_on_r4", framed(31, {mr(31, 3), li(3, 1), bl("mix"), sum(3, 3, 31)}));                 // 3 + b + a, and it never names r4
    // bdnz, and CTR read back afterwards
    function("counts", {li(5, 0), mtctr(3), i(Op::addi, 5, 5, 2), bdnz(-1), i(Op::mfspr, 3, 9), sum(3, 3, 5), blr()});
    // The ninth and tenth argument lie in the caller's frame.
    const int ninth = wide_ ? 112 : 8, size = wide_ ? 8 : 4;
    function("takes_ten", {load(11, ninth, 1), load(12, ninth + size, 1), i(Op::mulli, 11, 11, 10), sum(3, 11, 12), sum(3, 3, 10), blr()});
    function("gives_ten", framed(32, {li(0, 7), store(0, ninth, 1), li(0, 5), store(0, ninth + size, 1), li(10, 300), bl("takes_ten")}));
    // Through the host: apply(fn, x) calls fn(x, 1000); wastes() leaves rubbish in every scratch register.
    calls_host("applies", framed(29, {mr(31, 3), mr(30, 4), li(29, 40), mr(3, 30), mr(4, 31), external(), sum(3, 3, 29), sum(3, 3, 31)}), 6 + 5, kHostApply);
}

// Code that keeps to no convention: the callers save what they lose, and registers carry things nobody would expect in them.
inline void Ways::by_hand() {
    function("uses_r31", {sum(3, 3, 31), blr()});
    function("passes_on", framed(32, {bl("uses_r31"), i(Op::addi, 3, 3, 1)}));                              // names no r31, and hands it on
    function("gives_r31", framed(31, {i(Op::addi, 31, 3, 5), li(3, 100), bl("passes_on"), sum(3, 3, 31)}));                       // 100 + (a + 5) + 1 + (a + 5)
    function("returns_r30", {i(Op::addi, 30, 3, 7), blr()});
    function("takes_r30", framed(30, {li(30, 1), li(31, 2), bl("returns_r30"), sum(3, 30, 31)}));
    function("twice_r30", framed(29, {mr(29, 3), bl("returns_r30"), sum(29, 29, 30), mr(3, 29), bl("returns_r30"), mr(3, 30)}));                    // (a + a + 7) + 7
    function("compares", {i(Op::cmp, 0, 0, 3, 4), li(5, 77), blr()});
    function("by_flag", framed(32, {bl("compares"), mr(3, 5), bc_to(4, 0, 2), i(Op::addi, 3, 3, 1000)}));                         // 1077 when a < b
    function("carries", {i(Op::addc, 11, 3, 4), blr()});
    function("by_carry", framed(32, {bl("carries"), li(3, 0), i(Op::addze, 3, 3), i(Op::rlwinm, 11, 11, 0, 16, 31), i(Op::rlwinm, 3, 3, 16, 0, 15), sum(3, 3, 11)}));
    // Two functions that end in the same piece of code, which the analysis takes for a function of its own.
    const std::vector<Word> begin = {mflr(0), push(), store(0, kFrame + link(), 1), store(31, place(31), 1), store(30, place(30), 1), mr(31, 3)};
    std::vector<Word> early = begin, late = begin;
    for (const Word& w : {li(30, 1000), li(4, 1), bl("mix"), mr(31, 3), b("ending")}) early.push_back(w);
    for (const Word& w : {li(30, 2000), cmpwi(0, 31, 5), bc(12, 2, "ending"), i(Op::addi, 31, 31, 1), b("ending")}) late.push_back(w);
    function("early", early);
    function("late", late);
    function("ending", {sum(3, 30, 31), load(30, place(30), 1), load(31, place(31), 1), load(0, kFrame + link(), 1), mtlr(0), i(Op::addi, 1, 1, kFrame), blr()});
    function("both_endings", framed(30, {mr(31, 3), bl("early"), mr(30, 3), mr(3, 31), bl("late"), sum(3, 3, 30), sum(3, 3, 31)}));
    // LR after a call is the place the function came back to: this one saves it, and gives it back for nobody but this caller.
    function("nothing", framed(32, {li(5, 0)}));
    function("where", {mflr(12), bl("nothing"), mflr(3), mtlr(12), blr()});
}

inline void Ways::frames() {
    // The compilers' helpers, with r11 as the caller's stack pointer: called, and as the end of the function.
    const uint32_t at = c_.here(), restore = c_.address("restgpr_14") + 15 * 4, save = c_.address("savegpr_14") + 15 * 4;
    function("with_helpers", {mflr(0), store(0, link(), 1), push(), i(Op::addi, 11, 1, kFrame), bl_to(at + 4 * 4, save), mr(29, 3), mr(30, 4), i(Op::addi, 31, 3, 3), li(3, 2), bl("mix"),
        sum(3, 3, 29), sum(3, 3, 31), i(Op::addi, 11, 1, kFrame), raw(0x48000000 | ((restore - (at + 13 * 4)) & 0x03FFFFFC))});
    // Room for n bytes that nobody knew before (alloca): the old stack pointer is found through the one at r1.
    const Op stux = wide_ ? Op::stdux : Op::stwux;
    function("makes_room", {mflr(0), push(), store(0, kFrame + link(), 1), store(31, place(31), 1), store(30, place(30), 1), mr(31, 3),
        i(Op::neg, 4, 3), i(Op::rlwinm, 4, 4, 0, 0, 27), i(wide_ ? Op::extsw : Op::extsh, 4, 4), load(0, 0, 1), i(stux, 0, 1, 4), i(Op::addi, 30, 1, 96), i(Op::stw, 31, 0, 30), li(3, 5), li(4, 6), bl("mix"),
        i(Op::lwz, 5, 0, 30), sum(3, 3, 5),
        load(11, 0, 1), load(0, link(), 11), load(30, place(30) - kFrame, 11), load(31, place(31) - kFrame, 11), mtlr(0), mr(1, 11), blr()});
    // An address in the frame goes out: what lies there is seen by others.
    function("writes_there", {i(Op::stw, 4, 0, 3), blr()});
    function("local_variable", framed(32, {li(5, 1), i(Op::stw, 5, 0x60, 1), i(Op::addi, 3, 1, 0x60), li(4, 42), bl("writes_there"), i(Op::lwz, 3, 0x60, 1)}));
    // A way out before anything is saved.
    function("in_a_hurry", {cmpwi(0, 3, 0), bne(3), li(3, 5), blr(),
        mflr(0), push(), store(0, kFrame + link(), 1), store(31, place(31), 1), mr(31, 3), li(4, 0), bl("mix"), sum(3, 3, 31), load(31, place(31), 1), load(0, kFrame + link(), 1), mtlr(0), i(Op::addi, 1, 1, kFrame), blr()});
    // It ends in a call that never comes back; what lies behind it is another function.
    function("leaves_for_good", {mflr(0), push(), store(0, kFrame + link(), 1), store(31, place(31), 1), mr(31, 3), cmpwi(0, 3, 0), beq(7),
        i(Op::addi, 3, 31, 9), load(31, place(31), 1), load(0, kFrame + link(), 1), mtlr(0), i(Op::addi, 1, 1, kFrame), blr(), li(31, 0), bl("exits")});
    function("exits", {mflr(0), push(), li(11, 99), i(Op::sc, {}), nop(), b_to(-1)});
}

inline void Ways::conditions() {
    // CR2 to CR4 live across a call, and the callee has a use for CR3 too.
    const auto keeps = [&](int first, std::vector<Word> body) {
        body.insert(body.begin(), {i(Op::mfcr, 12), i(Op::stw, 12, 8 + 24, 1)});
        for (const Word& w : {i(Op::lwz, 12, 8 + 24, 1), i(Op::mtcrf, 0x20, 12), i(Op::mtcrf, 0x10, 12), i(Op::mtcrf, 0x08, 12)}) body.push_back(w);
        return framed(first, body);
    };
    function("inner_flags", keeps(32, {cmpwi(3, 3, 100), bl("compares"), li(3, 0), bc_to(12, 3 * 4 + 1, 2), li(3, 1)}));          // 1 unless a > 100
    function("outer_flags", keeps(31, {cmpwi(3, 3, 5), cmpwi(4, 4, 5), mr(31, 4), bl("inner_flags"), bc_to(4, 3 * 4 + 2, 2), i(Op::addi, 3, 3, 10), bc_to(4, 4 * 4, 2), i(Op::addi, 3, 3, 100),
        sum(3, 3, 31)}));                                               // 1 + (a == 5 ? 10) + (b < 5 ? 100) + b
    function("flag_as_number", {cmpwi(0, 3, 4), cmpwi(7, 4, 4), i(Op::mfcr, 5), i(Op::rlwinm, 3, 5, 3, 31, 31), i(Op::rlwinm, 5, 5, 31, 30, 30), sum(3, 3, 5), blr()});     // eq of CR0, twice gt of CR7
    // a + (a + 1), and 1000 more unless a is 0, across a host function that leaves rubbish in every scratch register
    calls_host("wasted", keeps(30, {mr(31, 3), i(Op::addi, 30, 3, 1), cmpwi(3, 3, 0), external(), li(4, 0), bc_to(12, 3 * 4 + 2, 2), li(4, 1000), sum(3, 30, 31), sum(3, 3, 4)}), 5 + 2 + 3, kHostWastes);
    // u32 atomic_add(p, v)
    function("atomic_add", {i(Op::lwarx, 5, 0, 3), sum(5, 5, 4), i(Op::stwcx_rc, 5, 0, 3), bne(-3), mr(3, 5), blr()});
    // Sticky SO, set in one function and seen in another's comparison.
    function("overflows", {lis(4, 0x7FFF), i(Op::add, {4, 4, 4}, tool::kOe), blr()});
    function("sees_overflow", framed(32, {li(0, 0), i(Op::mtspr, 1, 0), bl("overflows"), cmpwi(0, 3, 0), li(3, 0), bc_to(4, 3, 2), li(3, 1), li(0, 0), i(Op::mtspr, 1, 0)}));
}

inline void Ways::numbers() {
    const int f31 = 0x50, f30 = 0x60;                                   // both halves of each on the 750 family
    const auto saves_floats = [&](std::vector<Word> body) {
        std::vector<Word> w, restore;
        for (const auto& [f, at] : std::initializer_list<std::pair<int, int>>{{31, f31}, {30, f30}}) {
            w.push_back(i(Op::stfd, f, at, 1));
            if (!wide_) { w.push_back(i(Op::psq_st, f, at + 8, 1, 0, 0)); restore.push_back(i(Op::psq_l, f, at + 8, 1, 0, 0)); }
            restore.push_back(i(Op::lfd, f, at, 1));
        }
        w.insert(w.end(), body.begin(), body.end());
        w.insert(w.end(), restore.begin(), restore.end());
        return framed(31, w);
    };
    function("half", {i(Op::lfs, 0, 0, 13), i(Op::fmuls, 1, 1, 0), i(Op::lfs, 3, 8, 13), blr()});            // f1 * 0.5; f3 is lost
    // sum of half(p[k]) for n numbers, times 4, as an integer
    function("halves", saves_floats({mr(31, 3), i(Op::lfs, 31, 4, 13), i(Op::fmr, 30, 31), mr(5, 4), i(Op::stw, 5, 0x70, 1),
        i(Op::lfs, 1, 0, 31), bl("half"), i(Op::fadds, 31, 31, 1), i(Op::addi, 31, 31, 4), i(Op::lwz, 5, 0x70, 1), i(Op::addi, 5, 5, -1), i(Op::stw, 5, 0x70, 1), cmpwi(0, 5, 0), bne(-8),
        i(Op::lfs, 0, 12, 13), i(Op::fmuls, 31, 31, 0), i(Op::fadds, 31, 31, 30), i(Op::fctiwz, 0, 31), i(Op::stfd, 0, 0x78, 1), i(Op::lwz, 3, 0x7C, 1)}));
    // A third in each rounding mode, one after the other: written as an instruction, and through a function that sets the mode
    std::vector<Word> code = {mr(31, 3), i(Op::lfs, 31, 8, 13), i(Op::lfs, 30, 16, 13)};
    for (const int mode : {0, 1, 2, 3}) { code.push_back(i(Op::mtfsfi, 7, mode)); code.push_back(i(Op::fdiv, 3, 31, 30)); code.push_back(i(Op::stfd, 3, mode * 8, 31)); }
    code.push_back(bl("rounds_up"));
    code.push_back(i(Op::fdiv, 3, 31, 30));
    code.push_back(bl("rounds_down"));
    code.push_back(i(Op::fdiv, 4, 31, 30));
    code.push_back(i(Op::stfd, 3, 32, 31));
    code.push_back(i(Op::stfd, 4, 40, 31));
    code.push_back(i(Op::mtfsfi, 7, 0));
    function("rounds_up", {i(Op::mtfsfi, 7, 2), blr()});
    function("rounds_down_for", {i(Op::mtfsfi, 7, 3), blr()});
    function("rounds_down", framed(32, {bl("rounds_down_for")}));
    function("thirds", saves_floats(code));
    // The Cell: sums of denormal numbers, which its scalar unit computes and its vector unit takes for 0, in turns and round a loop
    if (wide_ && translated(Cpu::Cell, tool::encode(Op::vaddfp, {3, 1, 2})) && translated(Cpu::Cell, tool::encode(Op::lvx, {1, 0, 3}))) {
        function("units", {i(Op::lfd, 1, 0, 3), i(Op::lvx, 1, 0, 4), li(5, 16), li(6, 3), mtctr(6),
            i(Op::vaddfp, 3, 1, 1), i(Op::fadd, 3, 1, 1), i(Op::vaddfp, 4, 1, 3), i(Op::fadd, 4, 1, 3), i(Op::stvx, 3, 3, 5), i(Op::stfd, 3, 32, 3), i(Op::addi, 5, 5, 32), i(Op::stvx, 4, 3, 5), i(Op::stfd, 4, 40, 3),
            i(Op::addi, 5, 5, -32), bdnz(-10), li(3, 77), blr()});
    }
    // f(count, ...): the sum of `count` integers, and f1 when CR1 says that there is one
    function("variadic", {mflr(0), push(), store(0, kFrame + link(), 1), bc_to(4, 6, 2), i(Op::stfd, 1, 0x60, 1),
        store(4, 0x20, 1), store(5, 0x28, 1), store(6, 0x30, 1), store(7, 0x38, 1), store(8, 0x40, 1), store(9, 0x48, 1), store(10, 0x50, 1),
        mtctr(3), i(Op::addi, 4, 1, 0x18), li(3, 0), i(Op::addi, 4, 4, 8), load(5, 0, 4), sum(3, 3, 5), bdnz(-3), bc_to(4, 6, 6), i(Op::lfd, 0, 0x60, 1), i(Op::fctiwz, 0, 0), i(Op::stfd, 0, 0x68, 1),
        i(Op::lwz, 5, 0x6C, 1), sum(3, 3, 5), load(0, kFrame + link(), 1), mtlr(0), i(Op::addi, 1, 1, kFrame), blr()});
    function("calls_variadic", framed(31, {mr(31, 3), mtctr(3), i(Op::lfs, 1, 12, 13), li(3, 3), li(4, 10), li(5, 20), li(6, 30), i(Op::creqv, 6, 6, 6), bctrl(),                    // 64
        mr(0, 3), mtctr(31), mr(31, 0), li(3, 2), li(4, 500), li(5, 600), i(Op::crxor, 6, 6, 6), bctrl(), sum(3, 3, 31)}));                                              // + 1100
}

inline void Ways::system() {
    // The hook gives r3 and r5, and leaves rubbish in the other scratch registers.
    function("asks", framed(30, {mr(31, 3), i(Op::addi, 30, 4, 1), li(11, 7), i(Op::sc, {}), sum(3, 3, 5), sum(3, 3, 30), sum(3, 3, 31)}));
    function("traps", {i(Op::addi, 5, 3, 1), i(Op::twi, 31, 3, 0), sum(3, 3, 5), blr()});
    function("traps_if", {i(Op::addi, 6, 3, 2), i(Op::twi, 4, 3, 7), sum(3, 3, 6), blr()});
    // Turns interrupts on and goes round while scratch registers hold everything it knows: the hooks run `handler` in between.
    function("interrupted", {li(4, 1), li(5, 2), li(6, 3), li(7, 4), li(8, 5), i(Op::mfmsr, 9), i(Op::ori, 9, 9, 0x8000), i(Op::mtmsr, 9), mtctr(3), cmpwi(1, 3, 1000), li(11, 0),
        sum(11, 11, 4), sum(11, 11, 5), sum(11, 11, 6), sum(11, 11, 7), sum(11, 11, 8), bdnz(-5), mr(3, 11), bc_to(4, 1 * 4 + 0, 2), i(Op::addi, 3, 3, 1), blr()});              // 15 n + 1
    function("handler", {li(0, -1), li(4, -1), li(5, -1), li(6, -1), li(7, -1), li(8, -1), li(9, -1), li(10, -1), li(11, -1), li(12, -1), mtctr(0), cmpwi(0, 0, 0), cmpwi(1, 0, 0), i(Op::mtcrf, 0xC7, 0),
        i(Op::lwz, 3, 0x80, 13), i(Op::addi, 3, 3, 1), i(Op::stw, 3, 0x80, 13), blr()});
}

inline Program Ways::program() {
    calls();
    by_hand();
    frames();
    conditions();
    numbers();
    system();
    // The numbers of the floating-point functions, at r13: 0.5, 0, 1, 4, 3; then what `loop_calls` reads, and pointers to functions.
    std::vector<uint32_t> data = {0x3F000000, 0, 0x3F800000, 0x40800000, 0x40400000, 0, 0, 0, 1, 2, 3, 4};
    data.resize(16);
    for (const char* name : {"mix", "step", "variadic", "handler"}) data.push_back(c_.address(name));
    Program p = c_.program(c_.address("loop_calls"), kData, data, kDataBytes);
    p.imports.push_back({kHostApply, "host", "apply", 0, false});
    p.imports.push_back({kHostWastes, "host", "wastes", 0, false});
    p.targets = targets_;
    return p;
}

}  // namespace nue::legacy::ppc::test
