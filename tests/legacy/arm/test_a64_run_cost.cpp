// What a call of each kind costs: printed, for the README of src/legacy/arm/run/a64, and held against limits that only a mistake reaches.
#include "a64/landing/hand.hpp"

#include <chrono>

using namespace hand;

namespace {

constexpr uint64_t kGuest = 0x7100000000, kHost = 0x7F0000000000;
constexpr uint32_t kTimes = 1000000;

// The best of five: the machine does other things too.
template <class F> double nanoseconds(uint32_t times, const F& work) {
    double best = 1e30;
    for (int n = 0; n < 5; ++n) {
        const auto start = std::chrono::steady_clock::now();
        work();
        best = std::min(best, std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - start).count() / times);
    }
    return best;
}
void line(const char* what, double ns) { std::printf("  | %s | %.1f |\n", what, ns); }

[[gnu::noinline]] void nothing(A64Context& c) { __asm__ volatile("" : : "r"(&c) : "memory"); }
template <uint32_t n> void f(A64Context& c) { c.x[0] = n; }

// ---- the search alone. Each address comes from the last answer, so nothing is looked up ahead of time
double search(const A64Code& code, const std::vector<uint64_t>& places, uint32_t spread) {
    uint32_t found = 0;
    const double ns = nanoseconds(kTimes, [&] {
        uint32_t i = 1;
        for (uint32_t n = 0; n < kTimes; ++n) {
            const bool there = code.find(places[(i >> 8) % spread]) != nullptr;
            found += there;
            i = i * 1664525 + 1013904222 + there;
        }
    });
    CHECK_EQ(found, 5 * kTimes);
    return ns;
}
// The same work without the search.
double searchless(const std::vector<uint64_t>& places, uint32_t spread) {
    uint64_t sum = 0;
    const double ns = nanoseconds(kTimes, [&] {
        uint32_t i = 1;
        for (uint32_t n = 0; n < kTimes; ++n) { const bool there = places[(i >> 8) % spread] != 0; sum += there; i = i * 1664525 + 1013904222 + there; }
    });
    CHECK_EQ(sum, 5u * uint64_t(kTimes));
    return ns;
}

}  // namespace

TEST_CASE(find) {
    // A title: 13 modules, the largest with 250,000 functions in 60 MB of code, one behind the other.
    constexpr uint32_t kModules = 13, kFunctions[kModules] = {8, 250000, 20000, 3000, 3000, 3000, 3000, 3000, 3000, 3000, 3000, 3000, 60000};
    std::vector<std::vector<A64Entry>> rows(kModules);
    std::vector<A64Module> modules(kModules);
    std::vector<uint64_t> main, all;
    A64Code code;
    uint64_t at = kGuest;
    uint32_t random = 1;
    double attach = 0;
    for (uint32_t m = 0; m < kModules; ++m) {
        uint32_t offset = 0x40;
        for (uint32_t n = 0; n < kFunctions[m]; ++n) {
            rows[m].push_back({offset, n % 3 ? &f<1> : &f<2>});
            all.push_back(at + offset);
            if (m == 1) main.push_back(at + offset);
            random = random * 1664525 + 1013904223;
            offset += 16 + (random >> 25) * 4;                              // 268 bytes on the average
        }
        modules[m] = {kA64CodeVersion, "module", 0, nullptr, 0, (offset + 0xFFF) & ~0xFFFu, rows[m].data(), kFunctions[m], nullptr, 0, nullptr};
        const auto start = std::chrono::steady_clock::now();
        code.attach(modules[m], at);
        if (m == 1) attach = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
        at += modules[m].image_bytes;
    }
    std::vector<uint64_t> host;
    for (uint32_t n = 0; n < 4000; ++n) { host.push_back(kHost + n * 16); code.set(host.back(), &f<3>); }
    std::printf("  attach: %.2f ms for 250,000 functions in %u MB\n", attach, modules[1].image_bytes >> 20);
    // What a frame of a game calls, what a thread cannot keep all of, and what is in no cache of the processor either.
    const double near = search(code, main, 256) - searchless(main, 256), middle = search(code, main, 20000) - searchless(main, 20000);
    const double far = search(code, all, uint32_t(all.size())) - searchless(all, uint32_t(all.size())), functions = search(code, host, 256) - searchless(host, 256);
    line("`A64Code::find`, one of 256 functions of a large module", near);
    line("`A64Code::find`, one of 256 host functions", functions);
    line("`A64Code::find`, one of 20,000 of a large module", middle);
    line("`A64Code::find`, any of 357,008 in 13 modules", far);
    code.set(main[7] + 4, &f<3>);
    line("one of 20,000, when the host has replaced something in that module", search(code, main, 20000) - searchless(main, 20000));
    CHECK(near < 5000 && middle < 5000 && far < 20000 && functions < 5000);                 // a search through the whole list would take 100,000
}

namespace {

uint64_t none() { return 1; }
uint64_t four(uint64_t a, float b, int32_t c, const void* d) { return a + uint64_t(b) + uint64_t(c) + (d != nullptr); }
uint64_t ten(uint64_t a, uint64_t b, uint64_t c, uint64_t d, uint64_t e, uint64_t g, uint64_t h, uint64_t i, uint64_t j, uint64_t k) { return a + b + c + d + e + g + h + i + j + k; }
struct Vec4 { float x, y, z, w; };
struct Matrix { float m[16]; };
Vec4 scaled(const Vec4 a, float by) { return {a.x * by, a.y * by, a.z * by, a.w * by}; }
Matrix transposed(const Matrix& a) { Matrix r; for (int n = 0; n < 16; ++n) r.m[n] = a.m[n / 4 + n % 4 * 4]; return r; }

}  // namespace

TEST_CASE(calls) {
    static const A64Entry rows[] = {{0x100, &nothing}};
    static const A64Module main = module_of("main", rows, 0x1000);
    A64Code code;
    code.attach(main, kGuest);
    Thread t(code);
    A64Context& c = t.c;
    const auto host = [&](uint32_t n, A64Function function) { code.set(kHost + n * 16, function); return kHost + n * 16; };
    const auto many = [&](auto&& one) { return nanoseconds(kTimes, [&] { for (uint32_t n = 0; n < kTimes; ++n) one(); }); };
    a64_start(c, kGuest + 0x100);
    volatile A64Function direct = &nothing;
    line("a function of the guest, called by name", many([&] { direct(c); }));
    line("a function of the guest, through a pointer (`a64_go`)", many([&] { a64_go(c, kGuest + 0x100); }));
    const uint64_t zero = host(0, &a64_host<&none>), some = host(1, &a64_host<&four>), more = host(2, &a64_host<&ten>), vector = host(3, &a64_host<&scaled>), matrix = host(4, &a64_host<&transposed>);
    line("a host function without arguments (`a64_go` and `a64_host`)", many([&] { a64_go(c, zero); }));
    line("a host function with four, one a float", many([&] { a64_go(c, some); }));
    line("a host function with ten, two of them on the stack", many([&] { a64_go(c, more); }));
    line("a host function that takes a vector of four floats and gives one", many([&] { a64_go(c, vector); }));
    alignas(16) Matrix in{}, out{};
    line("a host function that takes a matrix by address and gives one", many([&] { c.x[0] = address(&in), c.x[8] = address(&out); a64_go(c, matrix); }));
    a64_set_fpcr(c, 1 << 24);
    line("a host function without arguments, when the guest flushes small numbers to zero", many([&] { a64_go(c, zero); }));
    a64_set_fpcr(c, 0);
    line("a function of the guest from the host (`a64_call`), without arguments", many([&] { a64_call(c, kGuest + 0x100); }));
    line("the same with four", many([&] { a64_call<uint64_t>(c, kGuest + 0x100, uint64_t(1), 1.5f, 3, &code); }));
    line("a thread: `a64_start` and the end of its first function", many([&] { a64_start(c, kGuest + 0x100); }));
    std::printf("  (the loop itself is in these numbers: %.1f)\n", many([&] { __asm__ volatile("" : : : "memory"); }));
}

// A longjmp: from `depth` functions deep to the one that waits.
static void deeper(A64Context& c) {
    if (!c.x[0]) return a64_go(c, kGuest + 0x220);
    --c.x[0];
    a64_go(c, kGuest + 0x300);
    __asm__ volatile("" : : : "memory");                                    // no tail call: the frame waits here
}
static uint64_t g_resumed;
static void waits(A64Context& c) {
    try { deeper(c); } catch (const A64Resume& r) { if (r.target != kGuest + 0x220) throw; ++g_resumed; }
}
TEST_CASE(resuming) {
    static const A64Entry rows[] = {{0x200, &waits}, {0x300, &deeper}};
    static const A64ResumePoint points[] = {{0x220, 0x200}};
    static const A64Module main = module_of("main", rows, points, 0x1000);
    A64Code code;
    code.attach(main, kGuest);
    Thread t(code);
    constexpr uint32_t kThrows = 20000;
    const auto jumps = [&](uint64_t depth) { return nanoseconds(kThrows, [&] { for (uint32_t n = 0; n < kThrows; ++n) { t.c.x[0] = depth; a64_go(t.c, kGuest + 0x200); } }); };
    line("a jump to a resume point (`A64Resume`) in the function that waits, or one below it", jumps(0));
    line("the same, out of ten functions", jumps(10));
    CHECK_EQ(g_resumed, 2 * 5 * uint64_t(kThrows));
}

TEST_MAIN_BEGIN
RUN(find);
RUN(calls);
RUN(resuming);
status_ = 1;                                                                // for one run: ctest shows what a test printed when it fails
TEST_MAIN_END
