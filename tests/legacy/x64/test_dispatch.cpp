// The run time without a recompiler: the table of addresses, calls between host and guest in both conventions, transfers that leave a function sideways. The guest
// functions are written by hand in the shape the recompiler gives them.
#include "nue_test.h"
#include "support/host.hpp"

namespace x64 = nue::legacy::x64;
using nue::x64test::Guest;
using namespace nue::legacy::x64;

static X64_FUNC(guest_add) { c.r[RAX] = c.r[RDI] + c.r[RSI]; c.r[RSP] += 8; }                                   // lea rax, [rdi+rsi]; ret
static X64_FUNC(guest_eighth) { c.r[RAX] = X64_STACK_LOAD(uint64_t, c.r[RSP] + 16); c.r[RSP] += 8; }            // the second stack argument of System V
static X64_FUNC(guest_fifth) { c.r[RAX] = X64_STACK_LOAD(uint64_t, c.r[RSP] + 0x28); c.r[RSP] += 8; }           // the first stack argument of Windows
static const X64Entry kFunctions[] = {{0x10, &guest_add}, {0x13, &guest_eighth}, {0x100, &guest_fifth}};
alignas(4096) static uint8_t g_image[0x1000];
static uint64_t image() { return reinterpret_cast<uint64_t>(g_image); }

static std::string g_fatal;
struct Stopped {};
static void stopped(const char* text) { g_fatal = text; throw Stopped{}; }

TEST_CASE(addresses) {
    CHECK(!x64::add_image("empty", image(), sizeof g_image, kFunctions, 0));
    static const X64Entry kUnsorted[] = {{0x20, &guest_add}, {0x10, &guest_add}};
    CHECK(!x64::add_image("unsorted", image(), sizeof g_image, kUnsorted, 2));
    CHECK(x64::add_image("guest.bin", image(), sizeof g_image, kFunctions, 3));
    CHECK(x64::find(image() + 0x10) == &guest_add);
    CHECK(x64::find(image() + 0x13) == &guest_eighth);
    CHECK(x64::find(image() + 0x100) == &guest_fifth);
    CHECK(x64::find(image() + 0x11) == nullptr);
    CHECK(x64::find(image() + 0xFFF) == nullptr);
    char text[96];
    CHECK_STR(x64::describe(image() + 0x20, text, sizeof text), "guest.bin+20");
    const uint64_t host = x64::add_host(&guest_add, "host_add");
    CHECK(x64::find(host) == &guest_add);
    CHECK_STR(x64::name_of(host), "host_add");
    CHECK(host > x64::hosts_base() && host != x64::add_host(&guest_add, "again"));
}

TEST_CASE(calls) {
    Guest g(Abi::SysV);
    const uint64_t top = g.c.r[RSP];
    CHECK_EQ(g.call(image() + 0x10, 40, 2), 42);
    CHECK_EQ(g.call(image() + 0x13, 1, 2, 3, 4, 5, 6, 7, 8), 8);
    CHECK_EQ(g.c.r[RSP], top);
    CHECK_EQ(g.c.mxcsr, 0x9FC0);
    Guest w(Abi::Win64);
    CHECK_EQ(w.call(image() + 0x100, 1, 2, 3, 4, 5), 5);
    CHECK_EQ(w.c.mxcsr, 0x1F80);
}

TEST_CASE(nowhere) {
    x64::set_fatal_handler(&stopped);
    Guest g;
    bool caught = false;
    try { g.call(image() + 0x11); } catch (const Stopped&) { caught = true; }
    CHECK(caught && g_fatal.find("guest.bin+11") != std::string::npos);
    caught = false;
    g_fatal.clear();
    try { g.call(0x1234); } catch (const Stopped&) { caught = true; }
    CHECK(caught && g_fatal.find("1234") != std::string::npos);
    x64::set_fatal_handler(nullptr);
}

// f calls g; g moves the stack pointer back into f's frame and returns to a place inside f, as an unwinder does.
static int g_landed = 0;
static X64_FUNC(thrower) { c.r[RSP] += 8; x64_nonlocal(c, image() + 0x500); }
static X64_FUNC(between) { x64_push64(c, 1); thrower(c); g_landed = -100; }
static X64_FUNC(catcher) {                             // what recomp/emit_function.cpp writes for a function with a resume point at +500
    const uint64_t entry_rsp = c.r[RSP];
    for (uint64_t at = ~uint64_t(0);;) try {
        switch (at) { case ~uint64_t(0): break; case 0x500: goto L_500; }
        x64_push64(c, 2);
        between(c);
        return;
    L_500:;
        ++g_landed;
        c.r[RSP] = entry_rsp + 8;
        return;
    } catch (const X64Resume& r) {
        if (r.frame > entry_rsp) throw;
        at = r.target - image();
    }
}
TEST_CASE(sideways) {
    Guest g;
    const uint64_t top = g.c.r[RSP];
    g.call(x64::add_host(&catcher, "catcher"));
    CHECK_EQ(g_landed, 1);
    CHECK_EQ(g.c.r[RSP], top);
}

TEST_CASE(processor) {
    X64Context c{};
    x64::cpuid_jaguar(c);
    CHECK_EQ(c.r[RAX], 0xD);
    CHECK(std::memcmp(&c.r[RBX], "Auth", 4) == 0);
    c.r[RAX] = 7; c.r[RCX] = 0;
    x64::cpuid_jaguar(c);
    CHECK_EQ(c.r[RBX], 8);                             // BMI1, and no AVX2
    {
        const x64::HostFloatMode keep;
        x64::apply_mxcsr(0x3F80);                      // round down
        volatile float a = 1.0f, b = 3.0f;
        volatile float down = a / b;                   // volatile, or the compiler may divide after the next call: it does not know what the call does to arithmetic
        x64::apply_mxcsr(0x5F80);                      // round up
        volatile float up = a / b;
        CHECK(down < up);
    }
    volatile float a = 1.0f, b = 3.0f;
    CHECK_EQ(a / b, 1.0f / 3.0f);
}

TEST_MAIN_BEGIN
    RUN(addresses);
    RUN(calls);
    RUN(nowhere);
    RUN(sideways);
    RUN(processor);
TEST_MAIN_END
