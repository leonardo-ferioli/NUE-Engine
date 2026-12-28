// Time in interpreted code: what an instruction costs, when the console is asked, and what it may do then; and code that changes under the interpreter's hands.
#include "guest.hpp"

using namespace interp_test;

static std::vector<uint32_t> g_places;

static void small(A32Asm& a) {                                  // 8 instructions of ARM and Thumb when r0 is 1, 3 more for each time round
    a.label("arm");
    a.mov(1, imm(0));
    a.label("again");
    a.add(1, 1, imm(3));
    a.subs(0, 0, imm(1));
    a.b("again", NE);
    a.adr(2, "thumb", 1);
    a.bx(2);
    a.label("thumb");
    a.t_lsl(0, 1, 0);
    a.t_bx(14);
}

TEST_CASE(every_instruction) {
    Guest g(Isa::V4T);
    const A32Asm a = g.put(small);
    g.host.poll = [](A32Context& c, uint8_t*) { g_places.push_back(c.r[15]); c.budget = 1; };
    g_places.clear();
    g.c.budget = 1;
    CHECK_EQ(g.call(kCode, {1}), 3u);
    const uint32_t thumb = a.address("thumb") | 1;
    const std::vector<uint32_t> wanted = {kCode, kCode + 4, kCode + 8, kCode + 12, kCode + 16, kCode + 20, thumb, thumb + 2};
    CHECK(g_places == wanted);                                  // before each instruction, with the place's key
    g_places.clear();
    g.host.poll = [](A32Context& c, uint8_t*) { g_places.push_back(c.r[15]); c.budget = 3; };
    g.c.budget = 3;
    CHECK_EQ(g.call(kCode, {1}), 3u);
    CHECK(g_places.size() == 2 && g_places[0] == kCode + 8 && g_places[1] == kCode + 20);      // the third one, and the third after it
}

TEST_CASE(a_poll_that_leaves) {
    Guest g(Isa::V5TE);
    g.put(small);
    for (uint32_t at = 0; at < 8; ++at) {                       // at each instruction in turn: every call returns, and the context can be used again
        static uint32_t left;
        left = at;
        g.host.poll = [](A32Context& c, uint8_t*) { c.budget = 1; if (!left--) a32_leave(c); };
        g.c.budget = 1;
        g.c.r[0] = 1;
        g.c.r[14] = kA32HostKey;
        CHECK(!a32_run(g.c, nullptr, kCode, kA32HostKey));
        CHECK(g.c.leaving == 2 && g.c.depth == 0);
        a32_stay(g.c);
    }
    // The console takes the guest elsewhere: a scheduler, a soft reset.
    const A32Asm a = g.put([](A32Asm& b) {
        b.label("spins");
        b.b("spins");
        b.label("elsewhere");
        b.mov(0, imm(42));
        b.bx(14);
    });
    static uint32_t elsewhere;
    elsewhere = a.address("elsewhere");
    g.host.poll = [](A32Context& c, uint8_t*) { c.budget = 100; c.r[15] = elsewhere; };
    g.c.budget = 1000;
    CHECK_EQ(g.call(kCode), 42u);
    CHECK(g.c.budget > 0 && g.c.budget <= 100);
}

// The cycles of a console, counted by hand for each instruction: S and N are fetches, the rest as in the data sheet of the ARM7TDMI.
constexpr A32InterpCosts kCosts = [] {
    A32InterpCosts k;
    k.arm_s[0] = 3;
    k.arm_n[0] = 5;
    k.thumb_s[0] = 2;
    k.thumb_n[0] = 4;
    k.word_n[0] = 7;
    k.word_s[0] = 6;
    k.half_n[0] = 1;
    return k;
}();
TEST_CASE(cycles) {
    Guest g(Isa::V4T);
    g.host.miss = &a32_interpret_miss<Isa::V4T, &kCosts>;
    const auto spent = [&](const std::function<void(A32Asm&)>& code, bool thumb = false) {
        g.put([&](A32Asm& a) { code(a); if (thumb) a.t_bx(14); else a.bx(14); });
        g.c.budget = 100000;
        g.c.z = 0;
        g.call(kCode | uint32_t(thumb), {kData, 2, 3});
        return 100000 - g.c.budget - (thumb ? 2 + 2 + 4 : 3 + 3 + 5);                                       // without the bx
    };
    CHECK_EQ(spent([](A32Asm& a) { a.add(3, 1, reg(2)); }), 3);                                             // S
    CHECK_EQ(spent([](A32Asm& a) { a.dp(ADD, 3, 1, by(2, LSL, 1)); }), 3 + 1);                              // S + I
    CHECK_EQ(spent([](A32Asm& a) { a.dp(ADD, 3, 1, by(2, LSL, 1), false, EQ); }), 3);                 // a condition that fails: S
    CHECK_EQ(spent([](A32Asm& a) { a.ldr(3, 0); }), 3 + 7 + 1);                                             // S + N + I
    CHECK_EQ(spent([](A32Asm& a) { a.ldrh(3, 0); }), 3 + 1 + 1);
    CHECK_EQ(spent([](A32Asm& a) { a.str(3, 0); }), 5 + 7);                                                 // 2 N
    CHECK_EQ(spent([](A32Asm& a) { a.strb(3, 0); }), 5 + 1);
    CHECK_EQ(spent([](A32Asm& a) { a.ldm(0, 0x38); }), 3 + 7 + 2 * 6 + 1);                                  // n S + N + I, where the first S is the fetch
    CHECK_EQ(spent([](A32Asm& a) { a.stm(0, 0x38); }), 5 + 7 + 2 * 6);                                      // 2 N + (n - 1) S
    CHECK_EQ(spent([](A32Asm& a) { a.swp(3, 1, 0); }), 3 + 2 * 7 + 1);
    CHECK_EQ(spent([](A32Asm& a) { a.mul(3, 1, 2); }), 3 + 2);                                              // S + m I, with 2 for m
    CHECK_EQ(spent([](A32Asm& a) { a.mull(Long::UMLAL, 3, 12, 1, 2); }), 3 + 4);                            // S + (m + 2) I
    CHECK_EQ(spent([](A32Asm& a) { a.b("next"); a.label("next"); }), 3 + 3 + 5);                            // 2 S + N
    CHECK_EQ(spent([](A32Asm& a) { a.t_ldr(3, 0); }, true), 2 + 7 + 1);
    CHECK_EQ(spent([](A32Asm& a) { a.t_push(0, true); a.t_bl("f"); a.t_pop(8, false); a.t_b("end"); a.label("f"); a.t_bx(14); a.label("end"); a.t_mov_any(14, 3); }, true),
             (4 + 7) + (2 * 2 + 2 + 4) + (2 + 2 + 4) + (2 + 7 + 1) + (2 + 2 + 4) + 2);
}

// ---- nothing of the code is kept: what is in memory now is what runs
TEST_CASE(code_that_changes) {
    Guest g(Isa::V4T);
    g.put([](A32Asm& a) { a.add(0, 0, imm(1)); a.bx(14); });
    CHECK_EQ(g.call(kCode, {1}), 2u);
    g.put([](A32Asm& a) { a.add(0, 0, imm(2)); a.bx(14); });    // overwritten between two calls
    CHECK_EQ(g.call(kCode, {1}), 3u);

    // A function that writes the instruction behind its next one. A processor with a pipeline would still run the old one there if it had fetched it: README.md, "Different".
    const A32Asm a = g.put([](A32Asm& b) {
        b.ldr_value(1, 0xE2800064);                             // add r0, r0, #100
        b.adr(2, "patched");
        b.str(1, 2);
        b.nop();
        b.nop();
        b.label("patched");
        b.add(0, 0, imm(1));
        b.bx(14);
    });
    CHECK_EQ(g.call(kCode, {1}), 101u);
    CHECK_EQ(g.word(a.address("patched")), 0xE2800064u);

    // A routine that is built on the stack and called there: copies the constant r1 into a mov, once in each state.
    const A32Asm s = g.put([](A32Asm& b) {
        b.label("builds");                                      // builds(x, y): y * 3 from code on the stack
        b.push(0x4010);
        b.sub(13, 13, imm(16));
        b.ldr_value(2, 0xE3A00000);                             // mov r0, #y
        b.dp(ORR, 2, 2, reg(1));
        b.str(2, 13, 0);
        b.ldr_value(2, 0xE0800080);                             // add r0, r0, r0, lsl #1
        b.str(2, 13, 4);
        b.ldr_value(2, 0xE12FFF1E);                             // bx lr
        b.str(2, 13, 8);
        b.mov(14, reg(15));
        b.bx(13);
        b.add(13, 13, imm(16));
        b.pop(0x4010);
        b.bx(14);
    });
    for (uint32_t y = 1; y < 200; y += 33) CHECK_EQ(g.call(s.address("builds"), {0, y}), 3 * y);
}

// ---- code that is written over a translated function: the table answers while the bytes are there, and the interpreter when they are not
static uint32_t g_translated;
A32_FUNC(adds_one) {
    ++g_translated;
    c.r[0] += 1;
    A32_RETURN(c.r[14]);
}
TEST_CASE(an_overlay) {
    Guest g(Isa::V4T);
    g.put([](A32Asm& a) { a.add(0, 0, imm(1)); a.bx(14); });
    uint8_t bytes[8];
    CHECK(a32_read_pages(&g.c, kCode, bytes, 8));
    uint32_t crc = ~0u;                                         // zlib's, as the recompiler writes it
    for (const uint8_t b : bytes) { crc ^= b; for (int n = 0; n < 8; ++n) crc = crc >> 1 ^ (crc & 1 ? 0xEDB88320 : 0); }
    const A32Entry entries[] = {{kCode, &adds_one}};
    const A32Extent extents[] = {{kCode, 8, ~crc}};
    A32Module module = module_of("overlay", entries);
    module.extents = extents;
    g.code.attach(module);
    g.code.compare(&a32_read_pages, &g.c);
    g.put([](A32Asm& a) { a.push(0x4000); bl_to(a, kCode); bl_to(a, kCode); a.pop(0x4000); a.bx(14); }, kCode + 0x100);
    g_translated = 0;
    CHECK_EQ(g.call(kCode + 0x100, {5}), 7u);
    CHECK_EQ(g_translated, 2u);
    g.put([](A32Asm& a) { a.add(0, 0, imm(10)); a.bx(14); });
    a32_wrote_code(g.c, kCode, 8);
    CHECK_EQ(g.call(kCode + 0x100, {5}), 25u);
    CHECK_EQ(g_translated, 2u);
    g.put([](A32Asm& a) { a.add(0, 0, imm(1)); a.bx(14); });
    a32_wrote_code(g.c, kCode, 8);
    CHECK_EQ(g.call(kCode + 0x100, {5}), 7u);
    CHECK_EQ(g_translated, 4u);
}

TEST_MAIN_BEGIN
RUN(every_instruction);
RUN(a_poll_that_leaves);
RUN(cycles);
RUN(code_that_changes);
RUN(an_overlay);
TEST_MAIN_END
