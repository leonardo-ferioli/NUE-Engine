// Runs the recompiled guest of make_guest.cpp.
#include "nue_test.h"
#include "support/host.hpp"
#include "guest.h"
#include "guest_places.h"

#include <cstdio>
#include <vector>

namespace x64 = nue::legacy::x64;
using nue::x64test::Guest;
using nue::x64test::Trap;

static uint64_t at(uint64_t place) { return guest_image + place; }

TEST_CASE(arithmetic) {
    Guest g;
    CHECK_EQ(g.call(at(k_add), 40, 2), 42);
    const uint32_t numbers[5] = {1, 20, 300, 4000, 0xFFFFFFFFu};
    CHECK_EQ(g.call(at(k_sum), reinterpret_cast<uint64_t>(numbers), 5), 4320);
    CHECK_EQ(g.call(at(k_sum), reinterpret_cast<uint64_t>(numbers), 0), 0);
    CHECK_EQ(g.call(at(k_divide), uint64_t(int64_t(-17)), 5), uint64_t(int64_t(-3)));
    CHECK_EQ(g.c.r[X64_RDX], uint64_t(int64_t(-2)));
    CHECK_EQ(g.c.r[X64_RCX], 5);
}
TEST_CASE(calls) {
    Guest g;
    const uint64_t top = g.c.r[X64_RSP];
    g.c.r[X64_RBX] = 77;
    CHECK_EQ(g.call(at(k_factorial), 20), 2432902008176640000ull);
    CHECK_EQ(g.c.r[X64_RBX], 77);
    CHECK_EQ(g.call(at(k_apply), at(k_factorial), 5), 121);
    CHECK_EQ(g.call(at(k_tail), at(k_factorial), 6), 720);
    CHECK_EQ(g.c.r[X64_RSP], top);
    CHECK_EQ(g.call(at(k_where)), at(k_where) + 5);
    CHECK_EQ(g.call(at(k_overlap), 4), 12);
}
TEST_CASE(jump_table) {
    Guest g;
    for (uint64_t i = 0; i < 4; ++i) CHECK_EQ(g.call(at(k_choose), i), 10 * i + 7);
    CHECK_EQ(g.call(at(k_choose), 4), ~0ull);
}
TEST_CASE(thread_pointer) {
    Guest g;
    const uint64_t block[3] = {1, 2, 0x1122334455667788ull};
    g.c.fs_base = reinterpret_cast<uint64_t>(block);
    CHECK_EQ(g.call(at(k_thread_word)), block[2]);
}
TEST_CASE(system_calls) {
    Guest g;
    bool trapped = false;
    try { g.call(at(k_system)); } catch (const Trap& t) { trapped = t.why.find("ud2") != std::string::npos && t.address > at(k_system); }
    CHECK(trapped);
    CHECK_EQ(g.c.r[X64_RAX], 1020);
    CHECK_EQ(nue::x64test::g_system_calls, 1);
}
TEST_CASE(moved_stack) {                               // the return address and the stack of somebody else's frame
    Guest g;
    alignas(16) uint64_t frame[4] = {at(k_add), 0, 0, 0};
    bool left = false;
    try { g.call(at(k_leave_far), reinterpret_cast<uint64_t>(frame)); } catch (const X64Resume& r) { left = r.target == at(k_add) && r.frame == reinterpret_cast<uint64_t>(frame + 1); }
    CHECK(left);
}

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc < 2) return 2;
    std::vector<uint8_t> image(1 << 20);               // the image in memory: code that is never run, and the constants next to it
    std::FILE* f = std::fopen(argv[1], "rb");
    const size_t bytes = f ? std::fread(image.data(), 1, image.size(), f) : 0;
    if (f) std::fclose(f);
    CHECK(bytes > 0);
    guest_image = reinterpret_cast<uint64_t>(image.data());
    CHECK(x64::add_image("guest.bin", guest_image, bytes, guest_functions, guest_function_count));
    x64::register_module(guest_module, bytes);
    CHECK(x64::module_at(at(k_add)) == &guest_module);
    RUN(arithmetic);
    RUN(calls);
    RUN(jump_table);
    RUN(thread_pointer);
    RUN(system_calls);
    RUN(moved_stack);
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() != 0;
}
