// The window of memory; guest threads with their control block and thread-local storage; a title that ends with its last thread.
#include "nue_test.h"
#include "support/guest.hpp"
#include "support/image_writer.hpp"

#include "nue_legacy/ps4/bridge/memory.hpp"
#include "nue_legacy/ps4/bridge/process.hpp"

#include <atomic>
#include <chrono>
#include <thread>

using namespace nue::legacy::ps4;
namespace x64 = nue::legacy::x64;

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

// Storage in two steps, as images that are linked together need it: the place first, what it starts with later; and once more for a module that is loaded again.
TEST_CASE(storage) {
    static uint32_t initial = 5;                       // kept by the layer: later threads start with it too
    Thread& mine = current_thread();
    const uint32_t m = reserve_tls_image(8, 64);
    CHECK(m > 0 && tls_offset(m) % 64 == 0);
    CHECK(mine.tcb->dtv[1] < m || mine.tcb->dtv[1 + m] == 0);
    fill_tls_image(m, &initial, 4);
    auto* v = static_cast<uint32_t*>(tls_address(m, 0));
    CHECK(reinterpret_cast<uint64_t>(v) == reinterpret_cast<uint64_t>(mine.tcb) - tls_offset(m) && reinterpret_cast<uint64_t>(v) % 64 == 0);
    CHECK(v[0] == 5 && v[1] == 0);
    v[0] = v[1] = 9;
    const uint64_t generation = mine.tcb->dtv[0];
    initial = 6;
    fill_tls_image(m, &initial, 4);
    CHECK(tls_address(m, 0) == v && v[0] == 6 && v[1] == 0 && mine.tcb->dtv[0] > generation);
    // one that does not fit into the room that running threads have
    const uint32_t large = add_tls_image(&initial, 4, 1 << 20, 16);
    auto* far = static_cast<uint32_t*>(tls_address(large, 0));
    CHECK(far[0] == 6 && far[(1 << 18) - 1] == 0 && reinterpret_cast<uint64_t>(far) % 16 == 0);
    CHECK(host_priority(256) == NUE_THREAD_PRIORITY_HIGH && host_priority(700) == NUE_THREAD_PRIORITY_NORMAL && host_priority(767) == NUE_THREAD_PRIORITY_LOW);
}

// A title whose main thread leaves while another one works: it ends with its last thread. That one ends where execution was to go on in a function that is not running, which
// the message tells.
static uint64_t eboot_image = 0;
static std::string g_stopped;
static std::atomic<int> g_order{0};
static std::atomic<int> g_worker_ended{0};
static int g_handler_ran = 0, g_told = 0, g_code = -1;
static void eboot_worker(X64Context& c) {
    std::this_thread::sleep_for(std::chrono::milliseconds(30));         // the main thread is gone by then, or not: it does not matter
    throw X64Resume{eboot_image + 0x24, c.r[RSP] + 4096};
}
static void eboot_handler(X64Context& c) { g_handler_ran = ++g_order; CHECK_EQ(c.r[RDI], 5); c.r[RSP] += 8; }
static void eboot_main(X64Context&) {
    add_exit_handler(eboot_image + 0x20, 5);
    ThreadDesc d;
    d.name = "last";
    d.entry = eboot_image + 0x10;
    CHECK(start_thread(d, nullptr, [](Thread&, uint64_t value) { CHECK_EQ(value, 3); g_worker_ended = 1; }));
    exit_thread(0);
}
TEST_CASE(last_thread) {
    static const X64Entry functions[] = {{0, &eboot_main}, {0x10, &eboot_worker}, {0x20, &eboot_handler}};
    static const uint32_t count = 3;
    static const X64Module recompiled = {functions, &count, &eboot_image, "eboot"};
    nue::ps4test::ImageWriter w(nue::ps4test::ImageKind::Program, "eboot");
    for (const char* name : {"main", "worker", "handler"}) w.function(name, nue::ps4test::Bytes(16, 0x90));
    const nue::ps4test::Bytes file = w.finish().file;
    std::string error;
    CHECK(load_module(file.data(), file.size(), {"/app0/eboot.bin", &recompiled}, &error) && link_modules(&error));
    CHECK_STR(error.c_str(), "");
    if (!error.empty()) return;
    x64::set_fatal_handler([](const char* text) { g_stopped = text; exit_thread(3); });
    set_exit_handler([](int c) { g_code = c; g_told = ++g_order; });
    CHECK(start_title({}));
    int code = -1;
    CHECK(wait_title(100'000, &code));
    for (int i = 0; i < 60'000 && !g_worker_ended; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    CHECK(g_worker_ended == 1);
    x64::set_fatal_handler(nullptr);
    CHECK(code == 0 && g_code == 0 && g_handler_ran == 1 && g_told == 2);
    CHECK(g_stopped.find("thread \"last\": execution was to go on at eboot.bin+24, which no function that is running has") != std::string::npos);
}

TEST_MAIN_BEGIN
    RUN(window);
    RUN(threads);
    RUN(storage);
    RUN(last_thread);
    if (!nue_test::failures()) {                       // the last check is the exit code: exit_title ends the process, with the code of the end that came first (0, not 5)
        std::printf("%d checks, and the end of the process\n", nue_test::checks());
        exit_title(5);
    }
TEST_MAIN_END
