// run() while the local store changes: code that is overwritten and comes back, programs that take turns at one address, one image at several places, programs that change themselves.
// The bytes decide what runs. Each program runs with the interpreter alone as well, and must come to the same end.
#include "test_runtime.hpp"

using namespace nue::legacy::cell_spu;
using namespace nue::legacy::cell_spu::test;

// ---- One instruction of a function is overwritten by a transfer while its caller runs, and later put back.
namespace {
int patched_f = 0, patched_main = 0;
Assembler patched() {
    Assembler a(0x4000);
    const Label loop = a.label(), f = a.label();
    a.i(Op::il, 3, 0);
    a.i(Op::il, 4, 30);
    a.bind(loop);
    a.call(f);                                                          // 0x4008
    a.i(Op::wrch, MfcCmd, 4);                                           // 0x400C: the transfer
    a.i(Op::ai, 4, 4, -1);                                              // 0x4010
    a.to(Op::brnz, 4, loop);
    a.stop(1);
    a.skip_to(0x4030);
    a.bind(f);
    a.i(Op::ai, 3, 3, 1);
    a.back();
    return a;
}
SPU_FUNC(patched_function) {
    ++patched_f;
    ctx.r[3] = spu_ai(ctx.r[3], 1);
    SPU_GO(ctx.r[0].u32[3]);
}
SPU_FUNC(patched_program) {
    if (ctx.pc == 0x400C) goto at_400C;
    ++patched_main;
    ctx.r[3] = spu_il(0);
    ctx.r[4] = spu_il(30);
at_4008:
    ctx.r[0] = spu_link(0x400C);
    ctx.pc = 0x4030;
    SPU_CALL(patched_function, 0x400C);
at_400C:
    SPU_WRCH(MfcCmd, ctx.r[4].u32[3], 0x4010);
    ctx.r[4] = spu_ai(ctx.r[4], -1);
    if (spu_not_zero(ctx.r[4])) goto at_4008;
    SPU_STOP(1, 0x401C);
}
std::vector<uint8_t> word_bytes(Op op, std::initializer_list<int32_t> operands) {
    const uint32_t w = isa::encode(op, operands).value_or(0);
    return {uint8_t(w >> 24), uint8_t(w >> 16), uint8_t(w >> 8), uint8_t(w)};
}
}  // namespace

TEST_CASE(code_overwritten_and_put_back) {
    const Assembler a = patched();
    add("patched", a, {{0x4000, patched_program}, {0x400C, patched_program}, {0x4030, patched_function}});
    const auto host = [](SPUContext& ctx, uint32_t left) {
        if (left != 20 && left != 10) return;
        const std::vector<uint8_t> w = word_bytes(Op::ai, {3, 3, left == 20 ? 100 : 1});
        std::memcpy(ctx.ls + 0x4030, w.data(), 4);
        code_written(ctx, 0x4030, 4);
    };
    auto s = make(a), want = make(a);
    s->machine.transfer = want->machine.transfer = host;
    CHECK(s->run(0x4000) == kStopped);
    CHECK(want->interpret(0x4000) == kStopped);
    CHECK(same_end(*s, *want));
    CHECK_EQ(s->word(3), 11u + 10 * 100 + 9);
    CHECK_EQ(patched_f, 11 + 9);                                        // before and after, and never in between
    CHECK_EQ(patched_main, 1);
    CHECK_EQ(missed_at(0x4008, 0x30), uint64_t(2 + 9 * 6 + 4));         // from behind the first transfer to the second: caller and function as one piece
    CHECK_EQ(missed_at(0x4008, 0x14), uint64_t(3));                     // the image again, up to the next place that has a function
}

// ---- A loader brings one program after the other to the same address. It knows two of the three.
namespace {
int loader_entered = 0, first_ran = 0, second_ran = 0;
Assembler loader() {
    Assembler a(0x5000);
    const Label loop = a.label();
    a.i(Op::il, 3, 0);
    a.i(Op::il, 4, 0);
    a.i(Op::ila, 20, 0x6000);
    a.bind(loop);
    a.i(Op::wrch, MfcCmd, 4);                                           // 0x500C
    a.i(Op::bisl, 0, 20);
    a.i(Op::ai, 4, 4, 1);                                               // 0x5014
    a.i(Op::ceqi, 5, 4, 6);
    a.to(Op::brz, 5, loop);
    a.stop(2);
    return a;
}
Assembler guest(int n) {
    Assembler a(0x6000);
    if (n == 0) a.i(Op::ai, 3, 3, 1);
    if (n == 1) a.i(Op::shli, 3, 3, 1), a.i(Op::ai, 3, 3, 3);
    if (n == 2) a.i(Op::xori, 3, 3, 0x55);
    a.back();
    a.align(16);
    return a;
}
SPU_FUNC(loader_program) {
    ++loader_entered;
    if (ctx.pc == 0x5014) goto at_5014;
    ctx.r[3] = spu_il(0);
    ctx.r[4] = spu_il(0);
    ctx.r[20] = spu_ila(0x6000);
at_500C:
    SPU_WRCH(MfcCmd, ctx.r[4].u32[3], 0x5010);
    ctx.r[0] = spu_link(0x5014);
    SPU_GO(ctx.r[20].u32[3]);
at_5014:
    ctx.r[4] = spu_ai(ctx.r[4], 1);
    ctx.r[5] = spu_ceqi(ctx.r[4], 6);
    if (spu_is_zero(ctx.r[5])) goto at_500C;
    SPU_STOP(2, 0x5024);
}
SPU_FUNC(first_guest) {
    ++first_ran;
    ctx.r[3] = spu_ai(ctx.r[3], 1);
    SPU_GO(ctx.r[0].u32[3]);
}
SPU_FUNC(second_guest) {
    ++second_ran;
    ctx.r[3] = spu_shli(ctx.r[3], 1);
    ctx.r[3] = spu_ai(ctx.r[3], 3);
    SPU_GO(ctx.r[0].u32[3]);
}
}  // namespace

TEST_CASE(programs_that_take_turns) {
    const Assembler a = loader();
    add("loader", a, {{0x5000, loader_program}, {0x5014, loader_program}});
    add("first", guest(0), {{0x6000, first_guest}});
    add("second", guest(1), {{0x6000, second_guest}});
    const auto host = [](SPUContext& ctx, uint32_t turn) {
        static constexpr int order[] = {0, 1, 0, 2, 1, 0};
        const std::vector<uint8_t> bytes = guest(order[turn]).bytes();
        std::memcpy(ctx.ls + 0x6000, bytes.data(), bytes.size());
        code_written(ctx, 0x6000, uint32_t(bytes.size()));
    };
    auto s = make(a), want = make(a);
    s->machine.transfer = want->machine.transfer = host;
    CHECK(s->run(0x5000) == kStopped);
    CHECK(want->interpret(0x5000) == kStopped);
    CHECK(same_end(*s, *want));
    CHECK_EQ(s->word(3), 170u);                                         // ((0 + 1) * 2 + 3 + 1 ^ 0x55) * 2 + 3 + 1
    CHECK(first_ran == 3 && second_ran == 2);
    CHECK_EQ(loader_entered, 1 + 6);
    CHECK_EQ(s->ctx.image_changed, 0u);                                 // none of the transfers touched the loader, so none sent it back to run()
    CHECK_EQ(missed_at(0x6000, 8), uint64_t(2));                        // the third program
}

// ---- One relocatable image at three places. At the last it does not begin at a quadword, where no program is loaded to: it is interpreted.
namespace {
std::vector<uint32_t> bases;
Assembler moving() {                                                    // adds the address it lies at to $3
    Assembler a(0);
    const Label next = a.label();
    a.to(Op::brsl, 10, next);
    a.bind(next);
    a.i(Op::ai, 11, 10, -4);
    a.i(Op::a, 3, 3, 11);
    a.back();
    return a;
}
SPU_FUNC(moving_program) {
    bases.push_back(ctx.base);
    ctx.r[10] = spu_link(ctx.base + 4);
    ctx.r[11] = spu_ai(ctx.r[10], -4);
    ctx.r[3] = spu_a(ctx.r[3], ctx.r[11]);
    SPU_GO(ctx.r[0].u32[3]);
}
}  // namespace

TEST_CASE(one_image_at_several_places) {
    const SPUImage& image = add("moving", moving(), {{0, moving_program}}, true);
    Assembler a(0x7000);
    a.i(Op::il, 3, 0);
    for (const int32_t at : {0x8010, 0x9100, 0xA004, 0x9100}) a.i(Op::brasl, 0, at);
    a.stop(3);
    auto s = make(a);
    for (const uint32_t at : {0x8010u, 0x9100u, 0xA004u}) std::memcpy(s->ls + at, image.bytes, image.size);
    auto want = std::make_unique<Spu>();
    std::memcpy(want->ls, s->ls, kLocalStore);
    CHECK(s->run(0x7000) == kStopped);
    CHECK(want->interpret(0x7000) == kStopped);
    CHECK(same_end(*s, *want));
    CHECK_EQ(s->word(3), 0x8010u + 2 * 0x9100 + 0xA004);
    CHECK(bases == (std::vector<uint32_t>{0x8010, 0x9100, 0x9100}));
    CHECK(s->ctx.base == 0 && s->ctx.image == nullptr);                 // the program that called it has no image
    CHECK_EQ(missed_at(0x7000), uint64_t(6));
    CHECK_EQ(missed_at(0xA004), uint64_t(4));
}

// ---- A program that writes over its own function, says `sync`, and calls it.
namespace {
int own_main = 0, own_f = 0;
Assembler changes_itself() {
    Assembler a(0xB000);
    const Label f = a.label();
    a.i(Op::stqa, 8, 0xB020);
    a.i(Op::sync);
    a.call(f);                                                          // 0xB008
    a.stop(4);
    a.skip_to(0xB020);
    a.bind(f);
    a.i(Op::ai, 3, 3, 1);
    a.back();
    a.align(16);
    return a;
}
SPU_FUNC(own_function) {
    ++own_f;
    ctx.r[3] = spu_ai(ctx.r[3], 1);
    SPU_GO(ctx.r[0].u32[3]);
}
SPU_FUNC(own_program) {
    if (ctx.pc == 0xB008) goto at_B008;
    ++own_main;
    spu_store(ls, 0xB020, ctx.r[8]);
    code_written(ctx, 0, kLocalStore);
    SPU_GO(0xB008);
at_B008:
    ctx.r[0] = spu_link(0xB00C);
    ctx.pc = 0xB020;
    SPU_CALL(own_function, 0xB00C);
    SPU_STOP(4, 0xB010);
}
}  // namespace

TEST_CASE(a_program_that_changes_itself) {
    const Assembler a = changes_itself();
    add("own", a, {{0xB000, own_program}, {0xB008, own_program}, {0xB020, own_function}});
    auto s = make(a), want = make(a);
    const SPURegister before = spu_load(s->ls, 0xB020);
    SPURegister after = before;
    spu_set_word(after, 0, isa::encode(Op::ai, {3, 3, 50}).value_or(0));
    s->ctx.r[8] = want->ctx.r[8] = after;
    CHECK(s->run(0xB000) == kStopped);
    CHECK(want->interpret(0xB000) == kStopped);
    CHECK(same_end(*s, *want));
    CHECK(s->word(3) == 50 && own_main == 1 && own_f == 0);

    s->ctx.r[8] = want->ctx.r[8] = before;                              // begins as another program, and becomes the known one in the middle
    CHECK(s->run(0xB000) == kStopped);
    CHECK(want->interpret(0xB000) == kStopped);
    CHECK(same_end(*s, *want));
    CHECK(s->word(3) == 51 && own_main == 1 && own_f == 1);
}

// ---- A host that says kReload instead of code_written(): run() looks, and goes on.
namespace {
int reloaded = 0;
Assembler reloads() {
    Assembler a(0xC000);
    a.i(Op::wrch, MfcCmd, 4);
    a.i(Op::br, 12);                                                    // 0xC004: to 0xC010
    a.skip_to(0xC010);
    a.i(Op::il, 3, 1);
    a.stop(5);
    return a;
}
SPU_FUNC(reloads_program) {
    ++reloaded;
    if (ctx.pc == 0xC004) goto at_C004;
    SPU_WRCH(MfcCmd, ctx.r[4].u32[3], 0xC004);
at_C004:
    ctx.r[3] = spu_il(1);
    SPU_STOP(5, 0xC018);
}
}  // namespace

TEST_CASE(a_host_that_asks_for_another_look) {
    const Assembler a = reloads();
    add("reloads", a, {{0xC000, reloads_program}, {0xC004, reloads_program}});
    for (const bool other : {false, true}) {
        reloaded = 0;
        auto s = make(a);
        s->machine.transfer = [other](SPUContext& ctx, uint32_t) {
            const std::vector<uint8_t> w = word_bytes(Op::il, {3, 2});
            if (other) std::memcpy(ctx.ls + 0xC010, w.data(), 4);
            ctx.leave = kReload;
        };
        CHECK(s->run(0xC000) == kStopped);
        CHECK(s->word(3) == (other ? 2u : 1u) && s->ctx.pc == 0xC018);
        CHECK_EQ(reloaded, other ? 1 : 2);                              // the same code after all: it goes on with its translation
    }
}

// ---- An image that is registered while the program it belongs to is interpreted.
namespace {
int late_f = 0;
SPU_FUNC(late_function) {
    ++late_f;
    ctx.r[3] = spu_ai(ctx.r[3], 1);
    SPU_GO(ctx.r[0].u32[3]);
}
}  // namespace

TEST_CASE(an_image_that_comes_late) {
    Assembler a(0xD000);
    const Label loop = a.label(), f = a.label();
    a.i(Op::il, 3, 0);
    a.i(Op::il, 4, 3000);
    a.bind(loop);
    a.call(f);
    a.i(Op::wrch, MfcCmd, 4);
    a.i(Op::ai, 4, 4, -1);
    a.to(Op::brnz, 4, loop);
    a.stop(6);
    a.skip_to(0xD030);
    a.bind(f);
    a.i(Op::ai, 3, 3, 1);
    a.back();
    auto s = make(a);
    s->machine.transfer = [&a](SPUContext&, uint32_t left) { if (left == 2000) add("late", a, {{0xD030, late_function}}); };
    CHECK(s->run(0xD000) == kStopped);
    CHECK_EQ(s->word(3), 3000u);
    CHECK(late_f > 1300 && late_f < 2000);                              // run() looks round after some thousand instructions
}

// ---- Two programs with the same instructions and different data behind them. The unknown one comes first; run() knows it again by its instructions, so the translation of the other
// is only noticed when it asks the registry again, after 4096 instructions of it. Until then it is interpreted, which is slower and not wrong.
namespace {
int same_f = 0;
Assembler with_data(uint32_t data) {
    Assembler a(0xF000);
    a.i(Op::ai, 3, 3, 1);
    a.back();
    a.quad(data, data, 0, 0);
    a.align(16);
    return a;
}
SPU_FUNC(same_function) {
    ++same_f;
    ctx.r[3] = spu_ai(ctx.r[3], 1);
    SPU_GO(ctx.r[0].u32[3]);
}
}  // namespace

TEST_CASE(the_same_instructions) {
    Assembler a(0xE000);
    const Label loop = a.label();
    a.i(Op::il, 3, 0);
    a.i(Op::il, 4, 6000);
    a.bind(loop);
    a.i(Op::wrch, MfcCmd, 4);
    a.i(Op::brasl, 0, 0xF000);
    a.i(Op::ai, 4, 4, -1);
    a.to(Op::brnz, 4, loop);
    a.stop(7);
    add("with data", with_data(2), {{0xF000, same_function}});
    auto s = make(a);
    s->machine.transfer = [](SPUContext& ctx, uint32_t left) {
        if (left != 6000 && left != 5000) return;
        const std::vector<uint8_t> bytes = with_data(left == 6000 ? 1 : 2).bytes();
        std::memcpy(ctx.ls + 0xF000, bytes.data(), bytes.size());
        code_written(ctx, 0xF000, uint32_t(bytes.size()));
    };
    CHECK(s->run(0xE000) == kStopped);
    CHECK_EQ(s->word(3), 6000u);
    CHECK(same_f >= 5000 - 4096 / 2 && same_f <= 5000);
}

// ---- What code_written() counts, and what it need not.
TEST_CASE(what_is_news) {
    SPUImage fixed{}, moves{}, whole{};
    fixed.address = 0x1000, fixed.size = 0x200;
    moves.relocatable = true, moves.address = 0x1000, moves.size = 0x200;
    whole.size = kLocalStore;
    auto s = std::make_unique<Spu>();
    SPUContext& ctx = s->ctx;
    const auto counts = [&](uint32_t address, uint32_t bytes) { const uint32_t before = ctx.image_changed; code_written(ctx, address, bytes); return ctx.image_changed != before; };
    CHECK(counts(0x8000, 16));                                          // no image is running: everything may be news
    ctx.image = &fixed;
    CHECK(!counts(0x0FF0, 16) && counts(0x0FF0, 17) && counts(0x1000, 4) && counts(0x11FF, 1) && !counts(0x1200, 0x4000) && counts(0x800, 0x4000));
    CHECK(counts(0x3FFF0, 0x1011) && !counts(0x3FFF0, 0x1010));         // round the end of the local store
    CHECK(counts(0, kLocalStore));
    ctx.image = &moves, ctx.base = 0x3FF00;                             // where it lies, not where its header says. It would go round the end, too
    CHECK(!counts(0x1000, 0x200) && counts(0x3FFFC, 4) && counts(0x3FE00, 0x101) && !counts(0x3FE00, 0x100) && counts(0xFC, 4) && !counts(0x100, 4));
    ctx.image = &whole;
    CHECK(counts(0x20000, 1));
}

TEST_MAIN_BEGIN
RUN(code_overwritten_and_put_back);
RUN(programs_that_take_turns);
RUN(one_image_at_several_places);
RUN(a_program_that_changes_itself);
RUN(a_host_that_asks_for_another_look);
RUN(an_image_that_comes_late);
RUN(the_same_instructions);
RUN(what_is_news);
TEST_MAIN_END
