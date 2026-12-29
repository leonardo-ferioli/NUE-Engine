#include "guest.h"
#include "nue_legacy/arm/a64/abi.hpp"
#include "nue_test.h"

#include <atomic>
#include <functional>
#include <stdexcept>
#include <thread>

using namespace nue::legacy::arm;

static Program g_program;
static uint64_t g_base;
static A64Code g_code;
static A64Host g_host = a64_default_host();
static std::atomic<uint32_t> g_spins;

// A guest thread: a context and a stack of its own.
struct Thread {
    A64Context c;
    alignas(16) uint8_t stack[16384];
    Thread() {
        a64_clear(c, g_host, g_code);
        c.x[31] = uint64_t(reinterpret_cast<uintptr_t>(stack + sizeof stack - 64));
    }
    template <class... A> uint64_t call(const char* name, A... a) {
        for (const Function& f : g_program.functions) if (f.name == name) return a64_call<uint64_t>(c, g_base + f.address, a...);
        throw std::runtime_error(name);
    }
};
static void threads(uint32_t count, const std::function<void(Thread&, uint32_t)>& what) {
    std::vector<std::thread> all;
    for (uint32_t i = 0; i < count; ++i) all.emplace_back([&, i] { Thread t; what(t, i); });
    for (std::thread& t : all) t.join();
}
// Two threads that begin each round together.
static void rounds(uint32_t count, const std::function<void(Thread&, uint32_t, uint32_t)>& what, const std::function<void()>& after) {
    std::atomic<uint32_t> ready[2] = {}, go{0};
    std::thread both[2];
    for (uint32_t i = 0; i < 2; ++i) both[i] = std::thread([&, i] {
        Thread t;
        for (uint32_t r = 1; r <= count; ++r) {
            ready[i].store(r);
            for (uint32_t turns = 0; go.load() < r; ++turns) if (turns > 2000) std::this_thread::yield();      // together, but not at any price on a busy machine
            what(t, i, r);
        }
        ready[i].store(count + 1);
    });
    for (uint32_t r = 1; r <= count; ++r) {
        while (ready[0].load() < r || ready[1].load() < r) std::this_thread::yield();
        if (r > 1) after();
        go.store(r);
    }
    for (std::thread& t : both) t.join();
    after();
}

struct alignas(64) Line { uint64_t v[8]; };
static Line g_memory[4];
static constexpr uint32_t kThreads = 4, kTimes = 50000;

static void counters() {
    for (const char* name : {"count_exclusive", "count_exclusive_plain", "count_add", "count_add_plain", "count_pair", "count_swap_pair"}) {
        g_memory[0] = {};
        threads(kThreads, [&](Thread& t, uint32_t) { t.call(name, &g_memory[0], kTimes); });
        CHECK_EQ(g_memory[0].v[0], uint64_t(kThreads * kTimes));
        CHECK_EQ(g_memory[0].v[1], std::strstr(name, "pair") ? uint64_t(2 * kThreads * kTimes) : 0);
    }
}
static void bytes() {                                                           // four counters in one word do not disturb each other
    uint8_t* const at = reinterpret_cast<uint8_t*>(&g_memory[0]);
    threads(kThreads, [&](Thread& t, uint32_t i) { t.call("count_byte", at + i, kTimes + i); });
    for (uint32_t i = 0; i < 8; ++i) CHECK_EQ(at[i], uint8_t(i < kThreads ? kTimes + i : 0));
}
static void lock() {
    threads(kThreads, [&](Thread& t, uint32_t) { t.call("count_locked", &g_memory[0], &g_memory[1], kTimes); });
    CHECK_EQ(g_memory[1].v[0], uint64_t(kThreads * kTimes));
    CHECK_EQ(g_memory[0].v[0], 0u);
}
static void dekker() {
    std::atomic<uint64_t> counted{0}, turned_away{0};
    threads(2, [&](Thread& t, uint32_t i) {
        for (uint32_t k = 0; k < 200000; ++k) {
            // The counter begins at 1000, and what turned somebody away is the 1 of the other.
            if (t.call("try_count", &g_memory[i], &g_memory[1 - i], &g_memory[2]) >= 1000) ++counted; else ++turned_away;
        }
    });
    std::printf("%llu counted, %llu turned away\n", static_cast<unsigned long long>(counted), static_cast<unsigned long long>(turned_away));
    CHECK_EQ(g_memory[2].v[0], 1000 + counted);
    CHECK_EQ(counted + turned_away, 400000u);
}
static void order() {
    uint32_t shown = 0;
    for (const char* name : {"announce", "announce_barrier", "announce_plain"}) {
        uint64_t seen[2] = {};
        uint32_t nobody = 0, both = 0;
        g_memory[0] = g_memory[1] = {};
        rounds(30000, [&](Thread& t, uint32_t i, uint32_t) { seen[i] = t.call(name, &g_memory[i], &g_memory[1 - i]); }, [&] {
            nobody += !seen[0] && !seen[1];
            both += seen[0] && seen[1];
            g_memory[0].v[0] = g_memory[1].v[0] = 0;
        });
        std::printf("%s: both saw the other in %u rounds, nobody anybody in %u\n", name, both, nobody);
        if (std::strcmp(name, "announce_plain") == 0) shown = nobody;
        else CHECK_EQ(nobody, 0u);
    }
    if (!shown && !nue_test::failures()) { std::printf("this machine did not show what the test looks for, not even without the order\n"); std::exit(77); }
}
static void publish() {
    for (const bool barriers : {false, true}) {
        g_memory[0] = g_memory[1] = {};
        uint32_t early = 0;
        threads(2, [&](Thread& t, uint32_t i) {
            for (uint64_t v = 1; v <= 300000; ++v) {
                if (i == 0) t.call(barriers ? "publish_barrier" : "publish", &g_memory[0], &g_memory[1], v);
                else {
                    const uint64_t data = t.call(barriers ? "look_barrier" : "look", &g_memory[0], &g_memory[1]);
                    early += data < t.c.x[1];
                }
            }
        });
        CHECK_EQ(early, 0u);
    }
}
static void spin() {
    threads(2, [&](Thread& t, uint32_t i) {
        if (i == 0) CHECK_EQ(t.call("wait", &g_memory[0]), 5u);
        else {
            while (g_spins.load() < 100) std::this_thread::yield();             // the waiting one lets others run each time round
            __atomic_store_n(&g_memory[0].v[0], uint64_t(5), __ATOMIC_RELEASE);
        }
    });
    CHECK(g_spins.load() >= 100);
}

int main(int argc, char** argv) {
    if (argc < 3) return 2;
    std::string error;
    if (!load(std::filesystem::path(argv[1]) / "guest", g_program, &error)) return std::printf("%s\n", error.c_str()), 1;
    alignas(4096) static uint8_t image[0x2000];
    std::copy(g_program.segments[0].bytes.begin(), g_program.segments[0].bytes.end(), image);
    g_base = uint64_t(reinterpret_cast<uintptr_t>(image));
    g_code.attach(guest_module, g_base);
    g_host.spin = [](A64Context&, uint64_t) { ++g_spins; std::this_thread::yield(); };
    g_memory[2].v[0] = 1000;
    const std::string name = argv[2];
    const struct { const char* name; void (*run)(); } cases[] = {{"counters", counters}, {"bytes", bytes}, {"lock", lock}, {"dekker", dekker}, {"order", order}, {"publish", publish}, {"spin", spin}};
    bool known = false;
    for (const auto& c : cases) if (name == c.name) { known = true; c.run(); }
    CHECK(known);
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
