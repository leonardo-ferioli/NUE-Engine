// Calls every function of the guest and compares with what it says it does, while the console interferes: at every poll an interrupt comes in, and with landings = "all"
// the host's stack is dropped there, at system calls and in a host function that the guest calls. The results must not notice.
#include "flow4.h"
#include "flow5.h"

#include "nue_legacy/arm/a32/run.hpp"
#include "nue_test.h"

#include <string>

using namespace nue::legacy::arm;

static const std::string kPoints = FLOW_POINTS;                             // none, loops, blocks
static const bool kDrop = std::string(FLOW_LANDINGS) == "all";              // every place where the guest leaves is a row of the table

struct Counts { int polls = 0, drops = 0, calls = 0; };
static Counts g_counts;
static bool g_quiet;                                                        // no interference, for counting cycles

// An interrupt, as a bridge delivers it: into IRQ mode, a handler that uses the flags and two registers of that mode, and back by the saved status register.
static void interrupt(A32Context& c, uint8_t* base) {
    if (c.mode & kIrqOff) return;
    const uint32_t key = c.r[15];
    a32_enter_exception(c, kModeIrq, (key & ~1u) + 4, key & 1);
    c.n = c.z = c.c = c.v = uint32_t(g_counts.polls & 1);
    c.r[13] = 0;
    a32_exception_return(c, base, c.r[14] - 4);
}
// The guest goes on without a host frame: every function returns to a32_run, which finds the place in the table.
static void drop(A32Context& c) {
    if (!kDrop || g_quiet) return;
    ++g_counts.drops;
    c.leaving = 1;
}
static void poll(A32Context& c, uint8_t* base) {
    ++g_counts.polls;
    c.budget = kPoints == "blocks" ? 7 : 1;
    interrupt(c, base);
    if (g_counts.polls % 3) drop(c);                                        // not always: a poll at the start of a function is met again when the guest comes back there
}

struct Machine {
    Program program;
    A32Code code;
    A32Host host = a32_default_host();
    A32Core core{host};
    A32Context& c = core.c;
    std::vector<uint8_t> image = std::vector<uint8_t>(kA32PageBytes), ram = std::vector<uint8_t>(kA32PageBytes);
    std::vector<uint8_t*> reads = std::vector<uint8_t*>(kA32Pages), writes = std::vector<uint8_t*>(kA32Pages);

    bool open(const std::filesystem::path& folder, const A32Module& module) {
        std::string error;
        CHECK(load(folder / module.name, program, &error));
        CHECK_EQ(module.code_hash, code_hash(program));
        if (program.segments.empty() || program.segments[0].bytes.size() > image.size()) return false;
        std::copy(program.segments[0].bytes.begin(), program.segments[0].bytes.end(), image.begin());
        reads[0x08000000 >> kA32PageShift] = image.data();
        reads[0x03000000 >> kA32PageShift] = writes[0x03000000 >> kA32PageShift] = ram.data();
        code.attach(module);
        code.set(0x0F000000, [](A32Context& g, uint8_t*) {                  // what visits_the_host calls: it uses what a function may use
            ++g_counts.calls;
            for (const int n : {0, 1, 2, 3, 12}) g.r[n] = 0xDEAD0000 + uint32_t(n);
            g.r[15] = g.r[14];
            drop(g);
        });
        host.svc = [](A32Context& g, uint8_t*, uint32_t number) { g.r[0] += number; drop(g); };
        host.poll = &poll;
        c.code = &code;
        c.read_pages = reads.data();
        c.write_pages = writes.data();
        return true;
    }
    uint32_t key(const char* name) const {
        for (const Function& f : program.functions) if (f.name == name) return uint32_t(f.address);
        std::printf("  no function %s\n", name);
        CHECK(false);
        return 0;
    }
    // Calls it, and says what else must be true after a call by the rules of the console.
    uint32_t call(const char* name, std::initializer_list<uint32_t> arguments) {
        for (int n = 4; n < 12; ++n) c.r[n] = 0x40404040u + uint32_t(n);
        c.r[13] = 0x03003F00;
        c.r[14] = kA32HostKey;
        int n = 0;
        for (const uint32_t v : arguments) c.r[n++] = v;
        c.mode = kModeSystem;
        c.budget = kPoints == "none" ? INT32_MAX : 1;
        const int failures = nue_test::failures();
        CHECK(a32_run(c, nullptr, key(name), kA32HostKey));
        CHECK_EQ(c.depth, 0u);
        CHECK_EQ(c.leaving, 0u);
        CHECK_EQ(c.r[13], 0x03003F00u);
        CHECK_EQ(c.mode, uint32_t(kModeSystem));
        for (int r = 4; r < 12; ++r) CHECK_EQ(c.r[r], 0x40404040u + uint32_t(r));
        if (nue_test::failures() != failures) std::printf("  ... in %s\n", name);
        return c.r[0];
    }
};

static void ways(Machine& m, bool v5) {
    const uint32_t thumb_values[] = {10, 20, 30, 40, 99, 99}, arm_values[] = {1, 2, 1, 4, 0xFFFFFFFF, 0xFFFFFFFF};
    for (const uint32_t i : {0u, 1u, 2u, 3u, 4u, 0x80000000u}) {
        const size_t n = i < 5 ? i : 5;
        CHECK_EQ(m.call("thumb_switch", {i}), thumb_values[n]);
        CHECK_EQ(m.call("arm_switch", {i}), arm_values[n]);
    }
    for (const uint32_t n : {1u, 2u, 10u}) {
        CHECK_EQ(m.call("sum", {n}), n * (n + 1) / 2);
        CHECK_EQ(m.call("t_sum", {n}), n * (n + 1) / 2);
        CHECK_EQ(m.call("nested", {n}), 3 * n * (n + 1));
    }
    for (const uint32_t x : {0u, 4u, 5u, 9u, 10u, 11u, 0xFFFFFFFFu}) {
        const int32_t s = int32_t(x);
        CHECK_EQ(m.call("sometimes_calls", {x}), s >= 10 ? 2 * x : x + 100);
        CHECK_EQ(m.call("returns_early", {x}), x == 0 ? 7 : s < 5 ? x : x - 5);
        CHECK_EQ(m.call("starts_late", {x}), s < 10 ? x + 3 : 50);
        CHECK_EQ(m.call("falls_into", {x}), (x + 1) * 2);
        CHECK_EQ(m.call("pops_pc", {x}), 3 * x);
    }
    CHECK_EQ(m.call("fib", {12}), 144u);
    CHECK(g_counts.calls >= 233);                                           // the leaves of it
    CHECK_EQ(m.call("asks_the_console", {100}), 115u);

    const uint32_t triple = m.key("t_triple"), twice = m.key("twice");
    CHECK_EQ(m.call("by_hand", {5, triple}), 16u);
    CHECK_EQ(m.call("by_hand", {5, twice}), 11u);
    CHECK_EQ(m.call("t_via", {5, triple}), 18u);
    CHECK_EQ(m.call("t_via", {5, twice}), 13u);
    std::memcpy(m.ram.data() + 0x10, &twice, 4);
    CHECK_EQ(m.call("by_memory", {5, 0x03000010}), 12u);
    CHECK_EQ(m.call("both_veneers", {7}), 42u);
    CHECK_EQ(m.call("even", {10}), 1u);
    CHECK_EQ(m.call("even", {7}), 0u);
    CHECK_EQ(m.call("odd", {20001}), 1u);                                   // in a constant piece of the host's stack

    const uint32_t numbers[][2] = {{0, 0}, {1, 0}, {0, 1}, {0xFFFFFFFF, 0}, {5, 0x80000000}, {6, 0x80000000}};
    for (const auto& a : numbers) for (const auto& b : numbers)
        CHECK_EQ(m.call("less_64", {a[0], a[1], b[0], b[1]}), uint32_t((uint64_t(a[1]) << 32 | a[0]) < (uint64_t(b[1]) << 32 | b[0])));

    CHECK_EQ(m.call("leaves_irq", {5, 0x1000000F}), 6u);                    // V comes back out of the saved status register
    CHECK_EQ(m.call("leaves_irq", {5, 0xE000000F}), 5u);
    CHECK_EQ(m.call("leaves_irq_to_thumb", {5, 0}), 7u);
    if (!v5) return;
    CHECK_EQ(m.call("blx_there", {5}), 46u);
    CHECK_EQ(m.call("blx_back", {5}), 20u);
    std::memcpy(m.ram.data() + 0x10, &triple, 4);
    CHECK_EQ(m.call("jumps_through_memory", {5, 0x03000010}), 15u);
}

// A jump table that somebody changed: the guest goes where no case is, and the console is told.
static uint32_t g_missed;
static void miss(Machine& m) {
    const uint32_t elsewhere = 0x08001235;
    std::memcpy(m.image.data() + 0x0C, &elsewhere, 4);
    m.host.stop = [](A32Context& c, A32Stop why, uint32_t address, uint32_t what) {
        g_missed = why == A32Stop::SwitchMiss && address == 0x0800000A ? what : 0;
        a32_leave(c);
    };
    m.c.r[0] = 0;
    m.c.r[14] = kA32HostKey;
    CHECK(!a32_run(m.c, nullptr, m.key("thumb_switch"), kA32HostKey));
    a32_stay(m.c);
    CHECK_EQ(g_missed, elsewhere);
}

// The cycles of whole functions, counted by hand from the table of the ARM7TDMI with every access at one cycle.
static void cycles(Machine& m) {
    g_quiet = true;
    m.host.poll = [](A32Context&, uint8_t*) {};
    const auto spent = [&](const char* name, std::initializer_list<uint32_t> arguments) {
        m.call(name, arguments);
        const int32_t before = 1 << 20;
        m.c.budget = before;
        int n = 0;
        for (const uint32_t v : arguments) m.c.r[n++] = v;
        m.c.r[14] = kA32HostKey;
        CHECK(a32_run(m.c, nullptr, m.key(name), kA32HostKey));
        return before - m.c.budget;
    };
    // sum: mov 1; n times add 1, subs 1, bne 3, of which the last is not taken: 1; mov 1; bx 3
    CHECK_EQ(spent("sum", {5}), 1 + 5 * 2 + 4 * 3 + 1 + 1 + 3);
    // sometimes_calls from 10 on: push of one register 2; cmp 1; bl 3; twice: mov 1, bx 3; add that does not run 1; pop 3; bx 3. Below: bl that does not run 1
    CHECK_EQ(spent("sometimes_calls", {10}), 2 + 1 + 3 + 1 + 3 + 1 + 3 + 3);
    CHECK_EQ(spent("sometimes_calls", {9}), 2 + 1 + 1 + 1 + 3 + 3);
    // product: mul 1 + 2 internal ones; mov 1; bx 3
    CHECK_EQ(spent("product", {6, 7}), 3 + 1 + 3);
    // t_same in t_sum: push of three 4; lsl 1; mov 1; the loop: lsl 1, bl 4, bx 3, add 1, sub 1, cmp 1, bgt 3 or 1; lsl 1; pop of two 4; pop of one 3; bx 3
    CHECK_EQ(spent("t_sum", {3}), 4 + 1 + 1 + 3 * (1 + 4 + 3 + 1 + 1 + 1) + 3 + 3 + 1 + 1 + 4 + 3 + 3);
    // t_via: push of two 3; lsl 1; bl 4; via_r4: bx 3; t_triple: lsl 1, add 1, bx 3; add 1; pop of one 3, twice; bx 3
    CHECK_EQ(spent("t_via", {5, m.key("t_triple")}), 3 + 1 + 4 + 3 + 1 + 1 + 3 + 1 + 3 + 3 + 3);
    // arm_switch by case 2: cmp 1, add into pc 3, b 3, mov 1, b 3, and again: cmp 1, add 3, b 3, mov 1, bx 3
    CHECK_EQ(spent("arm_switch", {2}), 1 + 3 + 3 + 1 + 3 + 1 + 3 + 3 + 1 + 3);
    g_quiet = false;
}

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    for (const A32Module* const module : {&flow4_module, &flow5_module}) {
        Machine m;
        g_counts = {};
        if (!m.open(argv[1], *module)) return 1;
        ways(m, module == &flow5_module);
        std::printf("%s: %d polls, %d times without the host's stack\n", module->name, g_counts.polls, g_counts.drops);
        CHECK(kPoints == "none" ? g_counts.polls == 0 : g_counts.polls > 100);
        CHECK(kDrop ? g_counts.drops > 100 : g_counts.drops == 0);
        if (kPoints == "blocks") cycles(m);
        miss(m);
    }
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
