// What the functions of make.hpp have to give, without the passes and with them, and what the hooks and the host find in the context.
#include "passes/both.hpp"

#include <algorithm>

using namespace nue::legacy::ppc::test;

namespace {
Both* g_both;
constexpr uint32_t kHostApply = 0xC0000008, kHostWastes = 0xC000000C, kNumbers = kData + 0x200;

// Runs a function of both programs: its result, and the registers it has to give back.
void expect(const char* name, uint32_t result, uint64_t r3 = 0, uint64_t r4 = 0, uint64_t r5 = 0) {
    Both& b = *g_both;
    b.run(b.plain.at(name), r3, r4, r5);
    PPCContext untouched = b.plain.ctx;
    mark_kept(untouched);
    const std::string marks = kept(untouched);
    ++nue_test::checks();
    const bool results = b.plain.ctx.r3.u32 == result && b.fast.ctx.r3.u32 == result, back = kept(b.plain.ctx) == marks && kept(b.fast.ctx) == marks;
    if (results && back) return;
    ++nue_test::failures();
    std::printf("  FAIL %s(%llx, %llx, %llx): %u, and with the passes %u, not %u\n", name, (unsigned long long)r3, (unsigned long long)r4, (unsigned long long)r5, b.plain.ctx.r3.u32, b.fast.ctx.r3.u32, result);
    if (!back) { show_difference(marks, kept(b.plain.ctx)); show_difference(marks, kept(b.fast.ctx)); }
}

template <class R, class... A> R call(PPCContextCell& c, uint8_t* base, uint32_t address, A... a) { return call_cell_code<R>(c, base, address, 0x1234, a...); }
template <class R, class... A> R call(PPCContext750& c, uint8_t* base, uint32_t address, A... a) { return call750<R>(c, base, address, a...); }

// Everything that a call may lose is lost.
void waste(PPCContext& c) {
    for (const uint32_t n : {0u, 4u, 5u, 6u, 7u, 8u, 9u, 10u, 11u, 12u}) c.r[n].u64 = 0xBAD00BAD00000000ull + n;
    for (uint32_t n = 0; n < 14; ++n) { c.f[n].f64 = -12345.0; set_second_half(c.f[n], 0x4059000000000000ull); }
    for (PPCCRRegister* cr : {&c.cr0, &c.cr1, &c.cr5, &c.cr6, &c.cr7}) cr->set(15);
    c.xer.ca = 1;
    c.ctr.u64 = 0xBAD0;
}

void set_up() {
    g_both->each([](Machine& m) {
        m.host(kHostApply, [](PPCContext& c, uint8_t* base) {
            const uint32_t function = c.r3.u32, x = c.r4.u32, result = call<uint32_t>(c, base, function, x, 1000u);
            waste(c);
            c.r3.u64 = result;
        });
        m.host(kHostWastes, [](PPCContext& c, uint8_t*) { waste(c); c.r3.u64 = 0xBAD3; });
        m.hooks.syscall = [](PPCContext& c, uint8_t*) {
            if (c.r11.u32 == 99) throw 99;                              // the thread ends
            const uint32_t a = c.r3.u32, b = c.r4.u32;
            waste(c);
            c.r3.u64 = a + 100;
            c.r5.u64 = b * 2;
        };
    });
}

TEST_CASE(calls) {
    const uint32_t mix = g_both->plain.at("mix"), step = g_both->plain.at("step");
    expect("choose", 11, 0);
    expect("choose", 22, 1);
    expect("choose", 12, 2);
    expect("loop_calls", 55, kData + 0x20, 4, step);
    expect("loop_calls", 10, kData + 0x20, 1, step);
    expect("fib", 610, 15);
    expect("tail_by_name", 42, 10);
    expect("tail_by_pointer", 121, 100, 0, mix);
    expect("hands_on_r4", 3 + 20 + 7, 7, 20);
    expect("counts", 14, 7);
    expect("gives_ten", 375);
    expect("applies", 3 * 9 + 1000 + 40 + 9, 9, mix);
    expect("applies", 9 + 2000 + 40 + 9, 9, step);
}
TEST_CASE(by_hand) {
    expect("gives_r31", 2 * 30 + 111, 30);
    expect("takes_r30", 39, 30);
    expect("twice_r30", 74, 30);
    expect("by_flag", 1077, 3, 4);
    expect("by_flag", 77, 4, 4);
    expect("by_carry", 0x10001, ~uint64_t(0), 2);
    expect("by_carry", 5, 2, 3);
    expect("early", 1000 + 3 * 8 + 1, 8);
    expect("late", 2009, 8);
    expect("late", 2005, 5);
    expect("both_endings", 1025 + 2009 + 8, 8);
    expect("where", g_both->plain.at("where") + 8);
}
TEST_CASE(frames) {
    expect("with_helpers", 2 * 50 + 60 + 9, 50, 60);
    for (const uint32_t n : {0u, 1u, 40u, 1000u}) expect("makes_room", 21 + n, n);
    expect("local_variable", 42);
    expect("in_a_hurry", 5, 0);
    expect("in_a_hurry", 40, 10);
    expect("leaves_for_good", 19, 10);
    int thrown = 0;
    for (Machine* m : {&g_both->plain, &g_both->fast}) try { m->run("leaves_for_good", 0); } catch (int code) { thrown += code; }
    CHECK_EQ(thrown, 198);
}
TEST_CASE(conditions) {
    expect("inner_flags", 1, 100);
    expect("inner_flags", 0, 101);
    expect("outer_flags", 1 + 10 + 100 + 4, 5, 4);
    expect("outer_flags", 1 + 5, 6, 5);
    expect("outer_flags", 0 + 100 + 3, 500, 3);
    expect("flag_as_number", 3, 4, 5);
    expect("flag_as_number", 2, 5, 5);
    expect("flag_as_number", 1, 4, 4);
    expect("wasted", 1, 0);
    expect("wasted", 2 * 6 + 1 + 1000, 6);
    expect("sees_overflow", kCell ? 0 : 1);
    g_both->each([](Machine& m) { to_be<uint32_t>(m.base + kNumbers, 40); });
    expect("atomic_add", 42, kNumbers, 2);
    CHECK(from_be<uint32_t>(g_both->plain.base + kNumbers) == 42 && from_be<uint32_t>(g_both->fast.base + kNumbers) == 42);
}
template <class C> void not_java(C& c) { if constexpr (requires { c.vscr; }) c.vscr = 0x10000; }          // NJ, as every thread of the console has it
TEST_CASE(numbers) {
    g_both->each([](Machine& m) { uint32_t at = kNumbers; for (const float v : {1.5f, 2.25f, -0.75f, 10.0f}) { to_be<uint32_t>(m.base + at, std::bit_cast<uint32_t>(v)); at += 4; } });
    expect("halves", 26, kNumbers, 4);
    const uint32_t variadic = g_both->plain.at("variadic");
    expect("calls_variadic", 1164, variadic);
    // Denormal numbers in both units of the Cell, once the recompiler has its vector instructions.
    if (const auto& all = g_both->plain.program.functions; std::any_of(all.begin(), all.end(), [](const FunctionSeed& f) { return f.name == "units"; })) {
        g_both->each([](Machine& m) {
            not_java(m.ctx);
            for (uint32_t k = 0; k < 64; k += 8) to_be<uint64_t>(m.base + kNumbers + k, 0x3333333333333333);
            to_be<uint64_t>(m.base + kNumbers, 5);                      // 5 times the smallest double
            for (uint32_t k = 0; k < 16; k += 4) to_be<uint32_t>(m.base + kNumbers + 0x100 + k, 0x00000007 + k);
        });
        expect("units", 77, kNumbers, kNumbers + 0x100);
        g_both->each([](Machine& m) {
            CHECK_EQ(from_be<uint64_t>(m.base + kNumbers + 32), uint64_t(10));
            CHECK_EQ(from_be<uint64_t>(m.base + kNumbers + 40), uint64_t(15));
            for (uint32_t k = 0; k < 16; k += 4) CHECK(from_be<uint32_t>(m.base + kNumbers + 16 + k) == 0 && from_be<uint32_t>(m.base + kNumbers + 48 + k) == 0);
        });
    }
    // The compiler must not make one division of six: each has its rounding mode.
    g_both->run(g_both->plain.at("thirds"), kNumbers);
    CHECK(g_both->same_kept("thirds"));
    constexpr uint64_t kThird = 0x3FD5555555555555;
    const uint64_t expected[6] = {kThird, kThird, kThird + 1, kThird, kThird + 1, kThird};
    g_both->each([&](Machine& m) { for (uint32_t k = 0; k < 6; ++k) CHECK_EQ(from_be<uint64_t>(m.base + kNumbers + 8 * k), expected[k]); });
}

uint32_t g_trapped[2];
TEST_CASE(what_the_hooks_find) {
    expect("asks", 2 * 11 + 3 * 5 + 101, 11, 5);                        // its number and arguments, which the hook reads, and its results
    g_both->each([](Machine& m) {
        g_trapped[0] = g_trapped[1] = 0;
        m.hooks.trap = [](PPCContext& c, uint32_t) { g_trapped[0] = c.r3.u32; g_trapped[1] = c.r5.u32; };
        CHECK_EQ(m.run("traps", 20), 41u);
        CHECK(g_trapped[0] == 20 && g_trapped[1] == 21);
        m.hooks.trap = [](PPCContext& c, uint32_t) { g_trapped[0] = c.r3.u32; g_trapped[1] = c.r6.u32; };
        g_trapped[0] = 0;
        CHECK_EQ(m.run("traps_if", 6), 14u);
        CHECK_EQ(g_trapped[0], 0u);
        CHECK_EQ(m.run("traps_if", 7), 16u);
        CHECK(g_trapped[0] == 7 && g_trapped[1] == 9);
    });
}

// An interrupt: a function of the guest runs inside a hook and uses every scratch register. The bridge puts back what it found in the context (README.md).
uint32_t g_handler;
int g_interrupts;
void interrupt(PPCContext& c, uint8_t* base) {
    static bool inside = false;
    if (inside) return;
    inside = true;
    const PPCContext before = c;
    call<void>(c, base, g_handler);
    c = before;
    c.downcount = 1;
    c.attention = 1;
    inside = false;
    ++g_interrupts;
}
TEST_CASE(interrupts) {
    g_handler = g_both->plain.at("handler");
    int counts[2] = {};
    int k = 0;
    g_both->each([&](Machine& m) {
        m.hooks.poll = [](PPCContext& c, uint8_t* base) { c.downcount = 1; interrupt(c, base); };
        m.hooks.enter = [](PPCContext& c, uint8_t* base, uint32_t) { interrupt(c, base); };
        m.hooks.msr_changed = [](PPCContext& c, uint8_t* base, uint32_t) { interrupt(c, base); };
        g_interrupts = 0;
        m.ctx.downcount = 1;
        m.ctx.attention = 1;
        CHECK_EQ(m.run("interrupted", 20), 301u);
        CHECK_EQ(m.run("interrupted", 1000), 15000u);
        CHECK_EQ(from_be<uint32_t>(m.base + kData + 0x80), uint32_t(g_interrupts));
        counts[k++] = g_interrupts;
    });
    CHECK(counts[0] > 1000);
    CHECK_EQ(counts[0], counts[1]);
    // And everything from before, with an interrupt at every loop and every function.
    calls();
    by_hand();
    frames();
    conditions();
    numbers();
}
}  // namespace

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc != 2) return 2;
    Both both;
    g_both = &both;
    CHECK(both.open(argv));
    if (nue_test::failures()) return 1;
    set_up();
    RUN(calls);
    RUN(by_hand);
    RUN(frames);
    RUN(conditions);
    RUN(numbers);
    RUN(what_the_hooks_find);
    RUN(interrupts);
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
