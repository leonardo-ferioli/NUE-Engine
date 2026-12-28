// The interpreter: whole programs, every instruction that computes as it stands in the local store, loads and stores and branches of every form, channels, stops, and where it ends.
#include "nue_legacy/cell_spu/runtime.hpp"
#include "nue_test.h"
#include "reference_cases.hpp"
#include "spu_asm.hpp"

#include <deque>
#include <memory>
#include <tuple>
#include <utility>

using namespace nue::legacy::cell_spu;
using namespace nue::legacy::cell_spu::test;

namespace {
// A machine that writes down what it is asked.
struct Machine final : SPUHost {
    std::deque<uint32_t> in;                                            // channel 29 gives these; when there are none, the program ends
    std::vector<std::pair<uint32_t, uint32_t>> written;
    std::vector<uint32_t> stops, halts, wrong;
    uint32_t counted = 7;
    bool go_on = false;                                                 // after a stop

    uint32_t read(SPUContext& ctx, uint32_t channel) override {
        if (channel == RdInMbox && !in.empty()) { const uint32_t v = in.front(); in.pop_front(); return v; }
        ctx.leave = kEnded;
        return channel;
    }
    void write(SPUContext&, uint32_t channel, uint32_t value) override { written.emplace_back(channel, value); }
    uint32_t count(SPUContext&, uint32_t) override { return counted; }
    void stop(SPUContext& ctx, uint32_t code) override { stops.push_back(code); if (!go_on) ctx.leave = kStopped; }
    void halt(SPUContext& ctx) override { halts.push_back(ctx.pc); }
    void illegal(SPUContext& ctx, uint32_t address, uint32_t word) override { wrong.push_back(address), wrong.push_back(word), ctx.leave = kEnded; }
};
struct Spu {
    alignas(128) uint8_t ls[kLocalStore] = {};
    SPUContext ctx{};
    Machine machine;
    Spu() { ctx.ls = ls, ctx.host = &machine; }
    SPULeave run(uint32_t from, uint64_t steps = 100000) { ctx.pc = from; ctx.leave = kStay; return interpret(ctx, steps); }
    uint32_t word(int r, uint32_t n = 0) const { return spu_word(ctx.r[r], n); }
    void set(int r, uint32_t v) { ctx.r[r] = spu_from(spu_all32(v)); }  // everywhere, as il does
};
std::unique_ptr<Spu> make(const Assembler& a) { auto s = std::make_unique<Spu>(); a.place(s->ls); return s; }
}  // namespace

// The sum of the mailbox: a loop, a channel that ends the program, the store of the result.
TEST_CASE(loop) {
    Assembler a(0x80);
    a.i(Op::il, 3, 0);
    a.i(Op::rdch, 4, RdInMbox);                                         // how many
    const Label loop = a.bound();
    a.i(Op::rdch, 5, RdInMbox);
    a.i(Op::ai, 4, 4, -1);
    a.i(Op::a, 3, 3, 5);
    a.to(Op::brnz, 4, loop);
    a.i(Op::wrch, WrOutMbox, 3);
    a.stop(0x102);
    auto s = make(a);
    s->machine.in = {5, 10, 20, 30, 40, 1000};
    CHECK(s->run(0x80) == kStopped);
    CHECK_EQ(s->word(3), 1100u);
    CHECK(s->machine.written == (std::vector<std::pair<uint32_t, uint32_t>>{{WrOutMbox, 1100}}));
    CHECK(s->machine.stops == std::vector<uint32_t>{0x102});
    CHECK_EQ(s->ctx.pc, a.here());                                      // after the stop
    CHECK_EQ(s->word(5, 1), 0u);                                        // a channel fills the first word and clears the others

    s->machine.in = {5, 10};                                            // runs dry: it ends inside, at the next instruction
    CHECK(s->run(0x80) == kEnded);
    CHECK_EQ(s->ctx.pc, a.address(loop) + 4);
}

// Factorial by calling itself, with frames as the ABI has them: the link at 16($sp) of the caller's frame, $80 kept for the caller.
TEST_CASE(calls) {
    Assembler a(0x1000);
    const Label factorial = a.label(), more = a.label();
    a.i(Op::il, 3, 10);
    a.call(factorial);
    a.stop(1);
    a.bind(factorial);
    a.i(Op::cgti, 4, 3, 1);
    a.to(Op::brnz, 4, more);
    a.i(Op::il, 3, 1);
    a.back();
    a.bind(more);
    a.i(Op::stqd, 0, 16, 1);
    a.i(Op::stqd, 80, -16, 1);
    a.i(Op::stqd, 1, -48, 1);
    a.i(Op::ai, 1, 1, -48);
    a.move(80, 3);
    a.i(Op::ai, 3, 3, -1);
    a.call(factorial);
    a.i(Op::mpyh, 5, 3, 80);                                            // 32 bits by 32 bits
    a.i(Op::mpyh, 6, 80, 3);
    a.i(Op::mpyu, 7, 3, 80);
    a.i(Op::a, 3, 5, 6);
    a.i(Op::a, 3, 3, 7);
    a.i(Op::ai, 1, 1, 48);
    a.i(Op::lqd, 80, -16, 1);
    a.i(Op::lqd, 0, 16, 1);
    a.back();
    auto s = make(a);
    s->set(1, 0x3FFD0);
    s->set(80, 0x12345678);
    CHECK(s->run(0x1000) == kStopped);
    CHECK_EQ(s->word(3), 3628800u);
    CHECK_EQ(s->word(1), 0x3FFD0u);
    CHECK_EQ(s->word(80), 0x12345678u);
    CHECK(s->word(0) == 0x1008 && s->word(0, 1) == 0 && s->word(0, 2) == 0 && s->word(0, 3) == 0);
}

// A switch: the table lies behind the branch, its place is found with a link that is not a call, and its words are brought to the front by a rotation.
TEST_CASE(jump_table) {
    Assembler a(0x200);
    const Label here = a.label(), table = a.label();
    Label at[4] = {a.label(), a.label(), a.label(), a.label()};
    const uint32_t start = a.here();
    a.to(Op::brsl, 10, here);
    a.bind(here);
    a.i(Op::shli, 4, 3, 2);
    const uint32_t from_here = a.here();
    a.word(0);                                                          // ai $11, $10, table - here: written when the distance is known
    a.i(Op::lqx, 5, 11, 4);
    a.i(Op::a, 6, 11, 4);
    a.i(Op::rotqby, 5, 5, 6);
    a.i(Op::bi, 5);
    a.align(16);
    a.word(0);                                                          // so that the table is not aligned
    a.bind(table);
    for (const Label l : at) a.word_of(l);
    for (int n = 0; n < 4; ++n) {
        a.bind(at[n]);
        a.i(Op::il, 7, 100 + n);
        a.stop(n);
    }
    auto s = make(a);
    const uint32_t ai = isa::encode(Op::ai, {11, 10, int32_t(a.address(table) - a.address(here))}).value_or(0);
    for (int n = 0; n < 4; ++n) s->ls[from_here + uint32_t(n)] = uint8_t(ai >> (24 - 8 * n));
    for (uint32_t n = 0; n < 4; ++n) {
        s->set(3, n);
        CHECK(s->run(start) == kStopped);
        CHECK_EQ(s->word(7), 100 + n);
        CHECK_EQ(s->machine.stops.back(), n);
    }
}

// A quadword has an address without its low four bits, and the local store goes round at its end: for data, for the program, for a link.
TEST_CASE(addresses) {
    Assembler a(0x400);
    a.load(3, 0x5007);
    a.i(Op::lqd, 4, 0, 3);                                              // 0x5007: the quadword at 0x5000
    a.i(Op::lqd, 5, 16, 3);
    a.load(6, 0x40002);
    a.i(Op::lqx, 7, 3, 6);                                              // 0x45009
    a.load(8, 0x3FFFF);
    a.i(Op::stqd, 4, 0, 8);                                             // the last quadword
    a.i(Op::stqd, 5, 16, 8);                                            // the first one
    a.i(Op::stqx, 5, 8, 3);                                             // 0x45006: 0x5000 again
    a.i(Op::lqa, 9, 0x3FFFC);
    a.i(Op::stqa, 9, 0x6008);
    a.i(Op::lqr, 10, 0x5010 - int32_t(a.here()));
    a.i(Op::stqr, 10, 0x6020 - int32_t(a.here()));
    a.stop(0);
    auto s = make(a);
    for (uint32_t n = 0; n < 32; ++n) s->ls[0x5000 + n] = uint8_t(n + 1);
    CHECK(s->run(0x400) == kStopped);
    CHECK_EQ(s->word(4), 0x01020304u);
    CHECK_EQ(s->word(5), 0x11121314u);
    CHECK_EQ(s->word(7), 0x01020304u);
    CHECK_EQ(s->word(9, 3), 0x0D0E0F10u);
    CHECK_EQ(s->word(10), 0x11121314u);
    CHECK(s->ls[0x3FFF0] == 1 && s->ls[0x3FFFF] == 16 && s->ls[0] == 0x11 && s->ls[15] == 0x20);
    CHECK(s->ls[0x5000] == 0x11 && s->ls[0x6000] == 1 && s->ls[0x6010] == 0 && s->ls[0x6020] == 0x11);

    Assembler end(0x3FFF0);                                             // runs on into address 0
    end.i(Op::il, 3, 1);
    end.i(Op::ai, 3, 3, 1);
    end.i(Op::ai, 3, 3, 1);
    end.i(Op::brsl, 4, 8);                                              // at 0x3FFFC: to 4, and the link is 0
    end.stop(9);
    end.stop(0x33);
    s = make(end);
    CHECK(s->run(0x3FFF0) == kStopped);
    CHECK_EQ(s->word(3), 3u);
    CHECK(s->word(4) == 0 && s->machine.stops.back() == 0x33 && s->ctx.pc == 8);
    CHECK(s->run(0x7FFFC) == kStopped);                                 // more bits than a program counter has
}

TEST_CASE(branches) {
    // Each condition with a register that has it and one that has not. The halfword is the lower one of the first word.
    struct Row { Op op; uint32_t value; bool taken; };
    const Row rows[] = {{Op::brz, 0, true}, {Op::brz, 0x10000, false}, {Op::brnz, 0, false}, {Op::brnz, 0x10000, true}, {Op::brhz, 0xABCD0000, true}, {Op::brhz, 1, false}, {Op::brhnz, 0xABCD0000, false},
                        {Op::brhnz, 0x8000, true}, {Op::biz, 0, true}, {Op::biz, 0x10000, false}, {Op::binz, 0, false}, {Op::binz, 0x10000, true}, {Op::bihz, 0xABCD0000, true}, {Op::bihz, 1, false},
                        {Op::bihnz, 0xABCD0000, false}, {Op::bihnz, 0x8000, true}};
    for (const Row& row : rows) {
        Assembler a(0x100);
        const bool to_register = isa::info(row.op).uses & isa::kIndirect;
        if (to_register) a.i(row.op, 3, 4); else a.i(row.op, 3, 0x40);
        auto s = make(a);
        s->ctx.r[3] = SPURegister{};
        spu_set_word(s->ctx.r[3], 0, row.value), spu_set_word(s->ctx.r[3], 1, ~0u);                             // the other words do not count
        s->set(4, 0x143);                                               // cut to a word
        CHECK(s->run(0x100, 1) == kStay);
        CHECK_EQ(s->ctx.pc, row.taken ? 0x140u : 0x104u);
    }
    Assembler a(0x100);
    a.i(Op::br, -0x80);
    a.i(Op::bra, 0x2000);
    a.i(Op::brasl, 5, 0x2000);
    a.i(Op::bisl, 6, 6);                                                // the same register: the target is read first
    a.i(Op::bisled, 7, 6);
    a.i(Op::hbrr, 8, 0x80), a.i(Op::hbra, 8, 0x80), a.i(Op::hbr, 8, 6);
    auto s = make(a);
    const auto one = [&](uint32_t at) { CHECK(s->run(at, 1) == kStay); return s->ctx.pc; };
    CHECK_EQ(one(0x100), 0x80u);
    CHECK_EQ(one(0x104), 0x2000u);
    s->set(5, ~0u);
    CHECK(one(0x108) == 0x2000 && s->word(5) == 0x10C && s->word(5, 3) == 0);
    s->set(6, 0x3000);
    CHECK(one(0x10C) == 0x3000 && s->word(6) == 0x110 && s->word(6, 1) == 0);
    s->machine.counted = 0;                                             // bisled: no event, no branch, but a link
    CHECK(one(0x110) == 0x114 && s->word(7) == 0x114);
    s->machine.counted = 1;
    CHECK(one(0x110) == 0x110 && s->word(7) == 0x114);
    for (const uint32_t at : {0x114u, 0x118u, 0x11Cu}) CHECK_EQ(one(at), at + 4);
}

// Every instruction that computes, from its word: the same as its function, in its own register, and nothing else changes.
TEST_CASE(one_of_each) {
    auto s = std::make_unique<Spu>();
    Random random(11);
    int wrong = 0;
    const uint32_t before = spu_host_mode_enter();                      // for the functions; the interpreter would do it by itself
    for (const Case& c : whole_cases()) {
        const std::vector<int32_t> n = numbers(c);
        for (int k = 0; k < 200; ++k) {
            for (SPURegister& r : s->ctx.r) r = random.register_of(is_single(c), is_double(c));
            s->ctx.fpscr = random.register_of(false, false);
            isa::Insn insn;
            insn.op = c.op, insn.rt = uint8_t(random.below(128)), insn.ra = uint8_t(random.below(128)), insn.rb = uint8_t(random.below(128)), insn.rc = uint8_t(random.below(128));
            if (k % 3 == 0) insn.ra = insn.rt;                          // the result over an operand
            if (k % 3 == 1) insn.rb = insn.rt;
            insn.imm = n[random.below(uint32_t(n.size()))];
            const uint32_t word = isa::encode(insn);
            for (uint32_t b = 0; b < 4; ++b) s->ls[0x200 + b] = uint8_t(word >> (24 - 8 * b));
            SPUContext want = s->ctx;
            const bool third = isa::info(c.op).uses & isa::kReadsC;
            SPURegister r{};
            c.run(r, want.fpscr, want.r[insn.ra], want.r[insn.rb], want.r[third ? insn.rc : insn.rt], insn.imm);
            if (isa::info(c.op).uses & isa::kWritesT) want.r[insn.rt] = r;
            want.pc = 0x204;
            CHECK(s->run(0x200, 1) == kStay);
            const bool good = std::memcmp(want.r, s->ctx.r, sizeof want.r) == 0 && same(want.fpscr, s->ctx.fpscr) && s->ctx.pc == want.pc;
            if (!good && wrong++ < 5) std::printf("  FAIL %s\n", isa::text(isa::decode(word), 0x200).c_str());
        }
    }
    spu_host_mode_leave(before);
    CHECK_EQ(wrong, 0);
}

// A program that looks at the flags of single precision: they stay until it clears them, and what happens in one word stays in that word.
TEST_CASE(flags_of_singles) {
    Assembler a;
    a.i(Op::il, 2, 0);
    a.i(Op::fscrwr, 2);
    a.i(Op::fa, 4, 3, 3);                                               // word 0 too large, word 1 fine, word 2 a denormal operand, word 3 fine
    a.i(Op::fscrrd, 10);
    a.i(Op::fm, 5, 6, 6);                                               // word 3 too small
    a.i(Op::fscrrd, 11);
    a.i(Op::frest, 7, 2);                                               // 1 / 0 four times
    a.i(Op::fscrrd, 12);
    a.i(Op::fa, 8, 6, 6);                                               // nothing
    a.i(Op::fscrrd, 13);
    a.i(Op::fscrwr, 2);
    a.i(Op::fscrrd, 14);
    a.stop(0);
    auto s = make(a);
    s->ctx.r[3].u32[3] = 0x7FFFFFFF, s->ctx.r[3].u32[2] = 0x3F800000, s->ctx.r[3].u32[1] = 1, s->ctx.r[3].u32[0] = 0x40000000;
    s->ctx.r[6].u32[3] = 0x3F800000, s->ctx.r[6].u32[2] = 0x40000000, s->ctx.r[6].u32[1] = 0, s->ctx.r[6].u32[0] = 0x1F800000;
    CHECK(s->run(0) == kStopped);
    const uint32_t want[5][4] = {{5, 0, 1, 0}, {5, 0, 1, 3}, {5, 0, 1, 0xF03}, {5, 0, 1, 0xF03}, {0, 0, 0, 0}};
    for (int r = 0; r < 5; ++r) for (uint32_t n = 0; n < 4; ++n) CHECK_EQ(s->word(10 + r, n), want[r][n]);
}

// A thread that does not hold a FloatMode gets the same numbers, and its own state back.
TEST_CASE(host_state) {
    Assembler a;
    a.load(3, 0x3F800000), a.load(4, 0x40400000);                       // 1 + 2^-24 * 3 and so on: something that is not cut the way it is rounded
    a.load(5, 0x33FFFFFF);
    a.i(Op::fa, 6, 3, 5);
    a.i(Op::fma, 7, 5, 5, 3);
    a.i(Op::fm, 8, 4, 5);
    a.stop(0);
    auto s = make(a);
    const uint32_t mode = spu_host_mode();
    CHECK(!spu_host_mode_is_set());
    CHECK(s->run(0) == kStopped);
    CHECK_EQ(spu_host_mode(), mode);
    CHECK_EQ(s->word(6), spu_word(exact::spu_fa(s->ctx.r[3], s->ctx.r[5]), 0));
    CHECK_EQ(s->word(6), 0x3F800000u);                                  // rounded it would be 0x3F800001
    CHECK_EQ(s->word(7), 0x3F800000u);
    CHECK_EQ(s->word(8), spu_word(exact::spu_fm(s->ctx.r[4], s->ctx.r[5]), 0));
}

TEST_CASE(halts) {
    struct Row { Op op; uint32_t a; int32_t b; bool halts; };
    const Row rows[] = {{Op::heq, 5, 5, true}, {Op::heq, 5, 6, false}, {Op::hgt, 6, 5, true}, {Op::hgt, ~0u, 5, false}, {Op::hlgt, ~0u, 5, true}, {Op::hlgt, 5, 5, false}, {Op::heqi, ~0u, -1, true},
                        {Op::heqi, 0x3FF, -1, false}, {Op::hgti, 1, 0, true}, {Op::hgti, ~0u, 0, false}, {Op::hlgti, ~0u, -2, true}, {Op::hlgti, 5, -1, false}};
    for (const Row& row : rows) {
        Assembler a(0x40);
        if (isa::info(row.op).shape == isa::Shape::HAB) a.i(row.op, 3, 4); else a.i(row.op, 3, row.b);
        a.stop(0);
        auto s = make(a);
        s->set(3, row.a), s->set(4, uint32_t(row.b));
        CHECK(s->run(0x40) == (row.halts ? kHalted : kStopped));        // also when the host says nothing
        CHECK_EQ(s->machine.halts.size(), size_t(row.halts));
        if (row.halts) CHECK(s->machine.halts[0] == 0x44 && s->ctx.pc == 0x44);
    }
}

TEST_CASE(words_that_are_no_instruction) {
    Assembler a(0x40);
    a.i(Op::il, 3, 1);
    a.word(0x5BE00000);
    auto s = make(a);
    CHECK(s->run(0x40) == kEnded);
    CHECK(s->machine.wrong == (std::vector<uint32_t>{0x44, 0x5BE00000}));
    CHECK_EQ(s->ctx.pc, 0x44u);                                         // stands at the word
    for (const auto& [op, first, second] : {std::tuple{Op::rdch, 3, int(WrSRR0)}, std::tuple{Op::wrch, int(RdMachStat), 3}, std::tuple{Op::wrch, int(RdSRR0), 3}}) {       // channels the wrong way
        Assembler b(0x40);
        b.i(op, first, second);
        s = make(b);
        CHECK(s->run(0x40) == kEnded);
        CHECK_EQ(s->machine.wrong.size(), size_t(2));
    }
}

TEST_CASE(stops_and_steps) {
    Assembler a(0x40);
    a.i(Op::il, 3, 1);
    a.stop(0x3FFF);
    a.i(Op::stopd);
    a.i(Op::il, 3, 2);
    a.i(Op::mfspr, 3, 1);
    a.i(Op::mtspr, 1, 3);
    a.i(Op::nop), a.i(Op::lnop), a.i(Op::dsync);
    a.i(Op::sync);
    a.i(Op::rchcnt, 4, WrOutMbox);
    a.i(Op::rchcnt, 5, RdMachStat);
    a.stop(5);
    auto s = make(a);
    s->machine.go_on = true;                                            // the host answers and the program goes on
    CHECK(s->run(0x40, 4) == kStay);
    CHECK(s->machine.stops == (std::vector<uint32_t>{0x3FFF, 0x3FFF}));
    CHECK(s->word(3) == 2 && s->ctx.pc == 0x50);
    s->machine.go_on = false;
    const uint32_t changed = s->ctx.image_changed;
    CHECK(s->run(0x50) == kStopped);
    CHECK_EQ(s->word(3), 0u);                                           // there are no special registers: 0
    CHECK_EQ(s->ctx.image_changed, changed + 1);                        // sync
    CHECK(s->word(4) == 7 && s->word(5) == 1);
    CHECK(s->run(0x50, 0) == kStay && s->ctx.pc == 0x50);
    s->ctx.leave = kReload;                                             // set already: nothing runs until somebody has looked
    CHECK(interpret(s->ctx, 10) == kReload);
    CHECK_EQ(s->ctx.pc, 0x50u);
}

// Code that writes code: the word is another one, so the instruction is another one, with and without `sync`.
TEST_CASE(code_that_changes) {
    Assembler a(0x100);
    const Label patched = a.label(), loop = a.label(), out = a.label();
    a.i(Op::il, 3, 0);
    a.bind(loop);
    a.align(16);
    a.bind(patched);                                                    // the first word of a quadword
    a.i(Op::ai, 3, 3, 1);
    a.i(Op::hgti, 3, 200);
    a.to(Op::brnz, 9, out);
    a.i(Op::il, 9, 1);
    a.to(Op::stqr, 8, patched);
    a.i(Op::sync);
    a.to(Op::br, loop);
    a.bind(out);
    a.stop(0);
    auto s = make(a);
    CHECK(s->run(0x100, 6) == kStay);                                   // il, three nops, and the instruction as it is: it has been decoded
    CHECK_EQ(s->word(3), 1u);
    s->ctx.r[8] = spu_load(s->ls, a.address(patched));
    spu_set_word(s->ctx.r[8], 0, isa::encode(Op::ai, {3, 3, 100}).value_or(0));
    s->set(9, 0);
    CHECK(s->run(0x100) == kStopped);
    CHECK_EQ(s->word(3), 101u);
}

// Where an image has a function the interpreter gives back.
TEST_CASE(until_translated_code) {
    Assembler a(0x100);
    for (int n = 0; n < 16; ++n) a.i(Op::ai, 3, 3, 1);
    a.stop(0);
    auto s = make(a);
    const auto none = [](SPUContext&, uint8_t*) {};
    const SPUFuncMapping absolute[] = {{0x100, none}, {0x120, none}, {0x128, nullptr}}, moving[] = {{0x0, none}, {0x30, none}};
    SPUImage image{};
    image.functions = absolute, image.function_count = 3;
    s->ctx.pc = 0x104;
    CHECK(interpret(s->ctx, 1000, &image) == kStay);
    CHECK(s->ctx.pc == 0x120 && s->word(3) == 7);
    CHECK(interpret(s->ctx, 1000, &image) == kStay && s->word(3) == 7); // stands there already
    s->ctx.pc = 0x124;
    CHECK(interpret(s->ctx, 1000, &image) == kStopped);                 // a place without a function is none
    CHECK_EQ(s->word(3), 14u);
    image.functions = moving, image.function_count = 2, image.relocatable = true;
    for (const uint32_t base : {0x100u, 0x110u}) {
        s->ctx.leave = kStay, s->ctx.base = base, s->ctx.pc = base + 4;
        CHECK(interpret(s->ctx, 1000, &image) == kStay);
        CHECK_EQ(s->ctx.pc, base + 0x30);
    }
}

// The assembler's program file: what a loader has to find in it.
TEST_CASE(program_file) {
    Assembler a(0x3000);
    a.i(Op::il, 3, 1);
    a.stop(0);
    const std::vector<uint8_t> f = a.elf(0x3000, "first", 64);
    const auto at = [&](size_t n) { return uint32_t(f[n]) << 24 | uint32_t(f[n + 1]) << 16 | uint32_t(f[n + 2]) << 8 | f[n + 3]; };
    CHECK(at(0) == 0x7F454C46 && f[4] == 1 && f[5] == 2);
    CHECK(at(16) == 0x00020017 && at(24) == 0x3000 && at(28) == 52 && at(40) == 0x00340020 && at(44) >> 16 == 2);
    const size_t code = 52, note = 84;
    CHECK(at(code) == 1 && at(code + 8) == 0x3000 && at(code + 16) == 8 && at(code + 20) == 72);
    CHECK_EQ(at(at(code + 4)), 0x40800083u);
    CHECK(at(note) == 4 && at(note + 16) == 0x34);
    CHECK_STR(reinterpret_cast<const char*>(f.data() + at(note + 4) + 12), "SPUNAME");
    CHECK_STR(reinterpret_cast<const char*>(f.data() + at(note + 4) + 0x14), "first");
}

TEST_MAIN_BEGIN
RUN(loop);
RUN(calls);
RUN(jump_table);
RUN(addresses);
RUN(branches);
RUN(one_of_each);
RUN(flags_of_singles);
RUN(host_state);
RUN(halts);
RUN(words_that_are_no_instruction);
RUN(stops_and_steps);
RUN(code_that_changes);
RUN(until_translated_code);
RUN(program_file);
TEST_MAIN_END
