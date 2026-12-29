// The table of functions under threads: eight run code of the guest while modules come and go and host functions are set and taken away. What does not change has to be
// found every time; what changes, as it was before or as it is after.
#include "a64/landing/hand.hpp"

#include <atomic>
#include <chrono>
#include <thread>

using namespace hand;

static constexpr uint64_t kMain = 0x100000000, kOther = 0x140000000, kHost = 0x7F0000000000;
static constexpr uint32_t kThreads = 8;

template <uint32_t n> static void f(A64Context& c) { c.x[0] = n; }
template <uint32_t n> static void adds(A64Context& c) { c.x[1] += n; }

// main: a loop that calls through pointers, to itself, to a host function that stays, and to whatever the test puts into x20 to x22.
static void loop(A64Context& c) {
    c.x[1] = 0;
    for (uint32_t n = 0; n < 64; ++n) {
        a64_go(c, kMain + 0x200);                                           // 1
        a64_go(c, kMain + 0x204 + n % 4 * 0x40);                            // 10
        a64_go(c, kHost + 16);                                              // 100
        a64_go(c, kMain + 0x2FFF00);                                        // 1000, in another unit of the guess
    }
}
static const A64Entry kMainRows[] = {{0x100, &loop}, {0x200, &adds<1>}, {0x204, &adds<10>}, {0x244, &adds<10>}, {0x284, &adds<10>}, {0x2C4, &adds<10>}, {0x2FFF00, &adds<1000>}};
static const A64Entry kSmallRows[] = {{0x0, &f<21>}, {0x7C, &f<22>}}, kLargeRows[] = {{0x40, &f<31>}, {0x5FFFF8, &f<32>}};

TEST_CASE(modules_come_and_go) {
    static const A64Module main = module_of("main", kMainRows, 0x300000), small = module_of("small", kSmallRows, 0x80), large = module_of("large", kLargeRows, 0x600000);
    A64Code code;
    code.attach(main, kMain);
    code.set(kHost + 16, &adds<100>);
    std::atomic<bool> over{false};
    std::atomic<uint32_t> wrong{0}, ready{0};
    std::atomic<uint64_t> rounds{0}, seen_there{0}, seen_gone{0};
    std::vector<std::thread> threads;
    for (uint32_t t = 0; t < kThreads; ++t) threads.emplace_back([&] {
        Thread guest(code, a64_default_host(), 65536);
        ++ready;
        for (uint64_t n = 0; !over; ++n) {
            if (!a64_start(guest.c, kMain + 0x100) || guest.c.x[1] != 64 * 1111) ++wrong;
            // These are at an address or they are not: another answer would be a mixture of two tables.
            const auto either = [&](uint64_t at, A64Function a, A64Function b = nullptr) {
                const A64Function is = code.find(at);
                if (is && is != a && is != b) ++wrong;
                ++(is ? seen_there : seen_gone);
            };
            either(kOther, &f<21>);                                         // `small` is here or 64 MB further on
            either(kOther + 0x7C, &f<22>);
            either(kOther + 0x4000000 + 0x7C, &f<22>);
            either(kOther + 0x100040, &f<31>, nullptr);
            either(kOther + 0x100000 + 0x5FFFF8, &f<32>);
            either(kHost + 32 + n % 512 * 16, &f<1>, &f<2>);
            uint64_t offset = 0;
            if (const A64Module* const m = code.module_at(kOther + 0x7C, &offset); m && (m != &small || offset != 0x7C)) ++wrong;
            if (code.find(kOther + 0x78) || code.find(kMain + 0x208)) ++wrong;
            ++rounds;
        }
    });
    while (ready < kThreads) std::this_thread::yield();
    const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(1500);
    uint32_t changes = 0;
    for (; std::chrono::steady_clock::now() < end || rounds < 1000; ++changes) {
        code.attach(small, changes % 2 ? kOther : kOther + 0x4000000);      // it moves
        if (changes % 3 == 0) code.attach(large, kOther + 0x100000);
        const uint64_t host = kHost + 32 + changes % 512 * 16;
        code.set(host, changes % 5 ? changes % 2 ? &f<1> : &f<2> : nullptr);
        code.set(kMain + 0x208 + 0x40 * 7, changes % 4 ? &f<9> : nullptr);  // in main, where none begins: from now on main's own functions are looked up the long way, and back
        if (changes % 3 == 1) code.detach(large);
        if (changes % 7 == 0) code.detach(small);
    }
    over = true;
    for (std::thread& t : threads) t.join();
    std::printf("  %u changes, %llu rounds of eight threads; %llu times there, %llu times not\n", changes, static_cast<unsigned long long>(rounds), static_cast<unsigned long long>(seen_there),
                static_cast<unsigned long long>(seen_gone));
    CHECK_EQ(wrong.load(), 0u);
    CHECK(changes > 100 && seen_there > 100 && seen_gone > 100);
}

// A module that is taken away by one thread and brought back at another place, while the others follow the pointer that says where it is, as a title does with its NROs.
TEST_CASE(published_modules) {
    static uint64_t image;
    static const A64Entry rows[] = {{0x40, [](A64Context& c) { c.x[0] = image; }}};
    static A64Module plugin = module_of("plugin", rows, 0x1000);
    plugin.image = &image;
    A64Code code;
    std::atomic<uint64_t> where{0};
    std::atomic<uint32_t> users{0}, wrong{0};
    std::atomic<bool> over{false};
    std::atomic<uint64_t> calls{0};
    std::vector<std::thread> threads;
    for (uint32_t t = 0; t < kThreads; ++t) threads.emplace_back([&] {
        Thread guest(code, a64_default_host(), 65536);
        while (!over) {
            if (!where) { std::this_thread::yield(); continue; }            // else eight threads that only look keep the one waiting that brings it
            ++users;                                                        // the title's own way to know that nobody uses it: count, and then look again
            if (const uint64_t at = where) { if (a64_call<uint64_t>(guest.c, at + 0x40) != at) ++wrong; ++calls; }
            --users;
        }
    });
    const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(700);
    for (uint32_t n = 0; std::chrono::steady_clock::now() < end || calls < 1000; ++n) {
        const uint64_t at = kOther + n % 1000 * 0x1000;
        code.attach(plugin, at);
        const uint64_t before = calls;
        where = at;
        while (calls == before) std::this_thread::yield();                  // at every place somebody calls it
        where = 0;
        while (users) std::this_thread::yield();
        code.detach(plugin);
    }
    over = true;
    for (std::thread& t : threads) t.join();
    CHECK_EQ(wrong.load(), 0u);
    CHECK(calls >= 1000);
}

TEST_MAIN_BEGIN
RUN(modules_come_and_go);
RUN(published_modules);
TEST_MAIN_END
