// What make.cpp wrote, run: every way out of a function, every way back into the middle of one.
#include "nue_legacy/arm/a64/abi.hpp"
#include "nue_test.h"
#include "ways.h"

#include <stdexcept>

using namespace nue::legacy::arm;

struct Stopped { A64Stop why; uint64_t address, what; };

static Program g_program;
static uint64_t g_base;
static A64Host g_host = a64_default_host();
static A64Code g_code;
static A64Context g_context;
static int g_open, g_spins, g_host_calls;
static constexpr uint64_t kDeep = 0x7F00000000, kImported = 0x7F00000100;

static uint64_t at(const std::string& name) {
    for (const Function& f : g_program.functions) if (f.name == "ways_" + name) return g_base + f.address;
    throw std::runtime_error("no function " + name);
}
template <class... A> static uint64_t call(const char* name, A... a) { return a64_call<uint64_t>(g_context, at(name), a...); }
template <class... A> static Stopped stops(const char* name, A... a) { try { call(name, a...); } catch (const Stopped& s) { return s; } return {A64Stop::Unimplemented, 0, 0}; }

static uint32_t resume_of(const std::string& name) {
    for (uint32_t i = 0; i < ways_module.resume_count; ++i) if (g_base + ways_module.resume_points[i].function == at(name)) return ways_module.resume_points[i].offset;
    throw std::runtime_error("no resume point in " + name);
}

// Between two guest functions: an object of the host that a guest's longjmp has to destroy.
static void deep(A64Context& c) {
    struct Open { Open() { ++g_open; } ~Open() { --g_open; } } open;
    ++g_host_calls;
    const uint64_t buffer = c.x[0], depth = c.x[1];
    a64_call<void>(c, at("dive"), buffer, depth, kDeep);
}
static uint64_t imported(uint64_t v) { return v * 10; }

TEST_CASE(returns) {
    CHECK_EQ(call("twice", 4), 8u);
    CHECK_EQ(call("maybe", 0), 21u);
    CHECK_EQ(call("maybe", 1), 42u);
    CHECK_EQ(call("falls", 1), 18u);
    CHECK_EQ(call("fallen", 2), 6u);
    CHECK_EQ(call("twice_unless_zero", 0), 99u);
    CHECK_EQ(call("twice_unless_zero", 7), 14u);
    const Stopped s = stops("asks_liar", 0);                                         // A64_CHECK_RETURNS
    CHECK(s.why == A64Stop::BadReturn && s.what == s.address + 4);
}
TEST_CASE(tables) {
    CHECK_EQ(call("table", 0), 10u);
    CHECK_EQ(call("table", 1), 12u);
    CHECK_EQ(call("table", 2), 12u);
    CHECK_EQ(call("table", 3), 6u);
    const Stopped s = stops("table", 4);
    CHECK(s.why == A64Stop::SwitchMiss && g_base + s.what == at("maybe"));
}
TEST_CASE(calls) {
    CHECK_EQ(call("over_word", 0), 0x00C0FFEFu);
    CHECK_EQ(call("calls_import", 4), 41u);
    CHECK_EQ(call("goes_to_import", 4), 40u);
    g_host.svc = [](A64Context&, uint32_t) {};
    const Stopped s = stops("asks_to_die", 0);                                       // and it came back after all
    CHECK(s.why == A64Stop::BadReturn);
}
TEST_CASE(loops) {
    static uint64_t word;
    g_host.spin = [](A64Context&, uint64_t) { if (++g_spins == 3) word = 17; };
    CHECK_EQ(call("waits", &word), 17u);
    CHECK_EQ(g_spins, 3);
}
TEST_CASE(resumes) {
    const uint64_t sp = g_context.x[31];
    CHECK_EQ(call("catches", 0, kDeep), 105u);
    CHECK_EQ(call("catches", 20, kDeep), 105u);                                      // through twenty frames of guest and host
    CHECK_EQ(g_host_calls, 20);
    CHECK_EQ(g_open, 0);
    CHECK_EQ(call("nest", 0, 0), 1000u);
    CHECK_EQ(call("nest", 6, 0), 1006u);                                             // seven activations have the same resume point: the first one is meant
    uint64_t buffer[4] = {};
    CHECK_EQ(call("flat", buffer), 8u);
    CHECK_EQ(call("jumps_to_itself", 100000), 100000u);
    CHECK_EQ(call("guarded_tails", 0, 5, 1), 10u);
    CHECK_EQ(call("guarded_tails", 1, 5, 1), 10u);
    CHECK_EQ(call("guarded_tails", 2, 5, 1), 15u);
    CHECK_EQ(g_context.x[31], sp);
    CHECK(g_code.resume_point(g_base + 0x1000) == false);
    // A buffer whose frame is gone: nobody takes the jump, and it comes out here.
    uint64_t gone[4] = {0, g_base + resume_of("catches"), g_context.x[31], 0};
    bool thrown = false;
    try { call("longjmp", gone, 1); } catch (const A64Resume& r) { thrown = r.target == gone[1]; }
    CHECK(thrown);
    uint32_t points = 0;
    for (uint64_t o = 0; o < 0x3000; o += 4) points += g_code.resume_point(g_base + o);
    CHECK_EQ(points, 5u);
}

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    std::string error;
    if (!load(std::filesystem::path(argv[1]) / "guest", g_program, &error)) return std::printf("%s\n", error.c_str()), 1;
    alignas(4096) static uint8_t image[0x4000];
    alignas(16) static uint8_t stack[1 << 20];
    std::copy(g_program.segments[0].bytes.begin(), g_program.segments[0].bytes.end(), image);
    std::memcpy(image + 0x3000, &kImported, 8);
    g_base = uint64_t(reinterpret_cast<uintptr_t>(image));
    g_code.attach(ways_module, g_base);
    g_code.set(kDeep, &deep);
    g_code.set(kImported, a64_host<&imported>);
    g_host.stop = [](A64Context&, A64Stop why, uint64_t address, uint64_t what) { throw Stopped{why, address, what}; };
    a64_clear(g_context, g_host, g_code);
    g_context.x[31] = uint64_t(reinterpret_cast<uintptr_t>(stack + sizeof stack - 64));
    try {
        RUN(returns);
        RUN(tables);
        RUN(calls);
        RUN(loops);
        RUN(resumes);
    } catch (const Stopped& s) { return std::printf("the guest stopped: %s %llx (%llx)\n", a64_stop_name(s.why), static_cast<unsigned long long>(s.address - g_base), static_cast<unsigned long long>(s.what)), 1; }
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
