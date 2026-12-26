// The window of memory, and guest threads with their control block and thread-local storage.
#include "nue_test.h"
#include "support/guest.hpp"

#include "nue_legacy/ps4/bridge/memory.hpp"

#include <atomic>
#include <thread>

using namespace nue::legacy::ps4;

TEST_CASE(window) {
    std::string error;
    CHECK(create_space({}, &error));
    const Space& s = space();
    std::printf("  window: %llx, %llu GiB, console addresses %d\n", (unsigned long long)s.base, (unsigned long long)(s.size >> 30), s.console_addresses);
    CHECK(s.size >= 2ull << 30 && s.base + s.size <= kGpuAddressLimit);
    const uint64_t a = reserve_range(0, 4 * kPage, 0, false), b = reserve_range(0, kPage, 1 << 20, false);
    CHECK(a && b && b % (1 << 20) == 0 && (b >= a + 4 * kPage || b < a));
    CHECK(!range_is_free(a + kPage, kPage));
    CHECK_EQ(reserve_range(a, kPage, 0, true), 0);
    CHECK(commit_pages(a, 2 * kPage, kCpuRead | kCpuWrite));
    auto* p = reinterpret_cast<uint8_t*>(a);
    CHECK_EQ(p[2 * kPage - 1], 0);
    p[5] = 42;
    int seen = 0;
    CHECK(hold_memory(p, 10, [&] { seen = p[5]; CHECK(hold_memory(p + 1, 1, [] {})); }));
    CHECK_EQ(seen, 42);
    CHECK(!hold_memory(p + 2 * kPage - 1, 2, [&] { seen = -1; }));
    CHECK_EQ(seen, 42);
    // whoever takes the memory away waits for the holder
    std::atomic<bool> holding{false}, gone{false};
    std::thread taker;
    CHECK(hold_memory(p, 1, [&] {
        taker = std::thread([&] { holding = true; decommit_pages(a, kPage); gone = true; });
        while (!holding) std::this_thread::yield();
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        CHECK(!gone);
    }));
    taker.join();
    CHECK(gone && !hold_memory(p, 1, [] {}));
    release_range(a, 4 * kPage);
    CHECK(range_is_free(a, 4 * kPage));
    CHECK_EQ(reserve_range(a, 4 * kPage, 0, true), a);
    release_range(a, 4 * kPage);
    release_range(b, kPage);
}

static std::atomic<int> g_ended{0};
static std::atomic<uint64_t> g_value{0}, g_id{0};
static void ready(Thread& t) { g_id = t.id; }
static void ended(Thread& t, uint64_t value) { g_value = value; CHECK_EQ(t.id, g_id.load()); ++g_ended; }
static void wait_for(int n) { for (int i = 0; i < 5000 && g_ended < n; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(1)); CHECK_EQ(g_ended.load(), n); }

TEST_CASE(threads) {
    static const uint32_t kInitial[2] = {7, 8};
    const uint32_t first = add_tls_image(kInitial, sizeof kInitial, 24, 16), second = add_tls_image(kInitial, 4, 4, 4);
    CHECK_EQ(first, 1);
    CHECK_EQ(tls_offset(first) % 16, 0);
    CHECK(tls_offset(second) >= tls_offset(first) + 4);
    ThreadDesc desc;
    desc.name = "worker";
    desc.argument = 5;
    // fs:[0] is the block's own address; the variables of an image are at fixed distances below it, and fresh in every thread
    desc.entry = guest::function<[](X64Context& c) {
        const Tcb* tcb = x64_load_plain<Tcb*>(c.fs_base);
        uint32_t v[3];
        std::memcpy(v, reinterpret_cast<const uint8_t*>(tcb) - tls_offset(1), 12);
        *static_cast<uint32_t*>(tls_address(1, 4)) += 1000;
        c.r[RAX] = tcb == current_thread().tcb && v[0] == 7 && v[1] == 8 && v[2] == 0 && *static_cast<uint32_t*>(tls_address(2, 0)) == 7 ? c.r[RDI] * 2 : 0;
    }>();
    for (int i = 1; i <= 3; ++i) { CHECK(start_thread(desc, &ready, &ended)); wait_for(i); CHECK_EQ(g_value.load(), 10); }
    // the end from deep inside, through a host function and two guest ones
    desc.entry = guest::function<[](X64Context& c) {
        const uint64_t inner = guest::function<[](X64Context&) { exit_thread(77); }>();
        const uint64_t middle = host<+[](X64Context& h, uint64_t f) { call_guest(h, f); }>("middle");
        c.r[RDI] = inner;
        guest::call(c, middle);
        c.r[RAX] = 1;
    }>();
    CHECK(start_thread(desc, &ready, &ended));
    wait_for(4);
    CHECK_EQ(g_value.load(), 77);
    // a host thread that never ran guest code gets registers and a stack of its own
    X64Context* mine = &current();
    std::thread([&] { CHECK(&current() != mine && current().fs_base != mine->fs_base && current().r[RSP]); }).join();
}

TEST_MAIN_BEGIN
    RUN(window);
    RUN(threads);
TEST_MAIN_END
