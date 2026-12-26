#include "guest.h"

#include "legacy/x86/guest_host.hpp"
#include "nue_test.h"

using namespace x86_test;

static uint32_t twice(uint32_t v) { return v * 2; }

int main(int argc, char** argv) {
    if (argc < 2) return 2;
    GuestHost g;
    if (!g.open(argv[1], guest_module)) return 1;
    const uint32_t esp = g.ctx.esp.u32;
    CHECK_EQ(g.call("sum", {3, 4}), 7u);
    CHECK_EQ(g.call("sum_stdcall", {0xFFFFFFFF, 2}), 1u);
    for (uint32_t n = 0; n < 5; ++n) g.put(0x12100 + 4 * n, 10 + n);
    g.ctx.ebx.u32 = 0x11111111; g.ctx.esi.u32 = 0x22222222; g.ctx.edi.u32 = 0x33333333;
    CHECK_EQ(g.call("total", {0x12100, 5, g.labels.at("sum_stdcall")}), 60u);
    CHECK_EQ(g.call("total", {0x12100, 0, 0}), 0u);
    CHECK(g.ctx.ebx.u32 == 0x11111111 && g.ctx.esi.u32 == 0x22222222 && g.ctx.edi.u32 == 0x33333333);
    CHECK_EQ(g.call("add64", {0xFFFFFFFF, 1, 1, 2}), 0u);
    CHECK_EQ(g.ctx.edx.u32, 4u);
    CHECK_EQ(g.call("signs", {uint32_t(-5)}), 0xFFFFFF80u);
    CHECK_EQ(g.call("signs", {0}), 0x7F01u);
    CHECK_EQ(g.call("signs", {9}), 0x7F00u);
    CHECK_EQ(g.call("tail", {5, 6, 1, 0}), 11u);
    CHECK_EQ(g.call("tail", {5, 6, 0, g.labels.at("add64")}), 5u);              // add64(5 | 6 << 32, 0 | address << 32)
    g.put(GuestHost::kBlock + 0x28, 0xCAFE);
    CHECK_EQ(g.call("block"), 0xCAFEu);
    CHECK_EQ(g.get(GuestHost::kBlock), 0xFFFFFFFFu);
    g.functions.set(0xB0000010, &host_function<&twice>, kFunctionPlain, "twice");
    g.put(0x12000, 0xB0000010);
    CHECK_EQ(g.call("host", {21}), 43u);
    CHECK_EQ(g.ctx.esp.u32, esp);
    bool stopped = false;
    try { call_guest(g.ctx, 0x12345, {}); } catch (const GuestFault& e) { stopped = e.address == 0x12345; }
    CHECK(stopped);
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
