#include "guest.h"

#include "legacy/x86/guest_host.hpp"
#include "nue_test.h"

using namespace x86_test;

namespace {
struct Exit { uint32_t code; };
uint32_t exit_guest(uint32_t code) { throw Exit{code}; }                         // the import that does not come back

struct Debugger final : Machine {
    int breakpoints = 0;
    void interrupt(X86Context&, uint32_t, uint32_t vector) override { breakpoints += vector == 3; }
};
}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) return 2;
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    GuestHost g;
    Debugger debugger;
    if (!g.open(argv[1], guest_module, &debugger)) return 1;
    const uint32_t esp = g.ctx.esp.u32;
    try {
        for (uint32_t n = 0; n < 4; ++n) CHECK_EQ(g.call("direct", {n}), 10 + n);
        for (const uint32_t n : {4u, 100u, 0xFFFFFFFFu}) CHECK_EQ(g.call("direct", {n}), 99u);       // outside of the table
        const uint32_t place[] = {0, 2, 1, 2, 2, 0, 2};
        for (uint32_t n = 0; n < 7; ++n) CHECK_EQ(g.call("levels", {n}), 20 + place[n]);
        for (uint32_t n = 0; n < 7; ++n) CHECK_EQ(g.call("older", {n}), 30 + place[n]);
        CHECK_EQ(g.call("levels", {7}), 29u);
        CHECK_EQ(g.call("older", {0x80000000}), 39u);
        for (uint32_t n = 0; n < 4; ++n) CHECK_EQ(g.call("unwind", {n}), 40 + n);
        CHECK_EQ(g.call("unwind", {4}), 49u);
        for (uint32_t n = 0; n < 9; ++n) CHECK_EQ(g.call("tail", {n}), 50 + n % 4);
        for (uint32_t n = 0; n < 4; ++n) CHECK_EQ(g.call("small", {n}), 60 + n);
        CHECK_EQ(g.call("small", {4}), 69u);

        // A table whose end nobody knows, with an index behind what the tool read: a function that stands there is called, and what is none stops with its address.
        const uint32_t table = g.labels.at("open.table");
        for (uint32_t n = 0; n < 3; ++n) CHECK_EQ(g.call("open", {n}), 70 + n);
        g.put(table + 12, g.labels.at("callback"));
        g.put(table + 16, 0x00700000);
        CHECK_EQ(g.call("open", {3}), 8u);
        uint32_t stopped = 0;
        try { g.call("open", {4}); } catch (const GuestFault& e) { stopped = e.address; }
        CHECK_EQ(stopped, 0x00700000u);
        g.ctx.esp.u32 = esp;

        const uint32_t space = g.labels.at("space");
        for (uint32_t n = 0; n < 6; ++n) {
            for (uint32_t k = 0; k < 4; ++k) { g.put(space + 4 * k, 100 + k); g.put(space + 64 + 4 * k, 0); }
            CHECK_EQ(g.call("copy", {space + 64, space, n}), space + 64 + 4 * (n & 3));
            for (uint32_t k = 0; k < 4; ++k) CHECK_EQ(g.get(space + 64 + 4 * k), k < (n & 3) ? 100 + k : 0u);
        }

        CHECK_EQ(g.call("handled", {0}), 1000u);
        CHECK_EQ(g.call("handled", {1}), 2001u);
        CHECK_EQ(g.call("apply", {37}), 42u);
        CHECK_EQ(g.call("method", {g.labels.at("object")}), 42u);
        CHECK_EQ(g.call("m0"), 0u);
        CHECK_EQ(g.call("lost"), 1234u);

        CHECK_EQ(g.call("checks", {5}), 5u);
        CHECK_EQ(debugger.breakpoints, 0);
        CHECK_EQ(g.call("checks", {0}), 0xFFFFFFFFu);
        CHECK_EQ(debugger.breakpoints, 1);
        g.functions.set(0xB0000010, &host_function<&exit_guest>, kFunctionPlain, "exit");
        g.put(0x30000, 0xB0000010);
        CHECK_EQ(g.call("fails", {0}), 0u);
        CHECK_EQ(g.ctx.esp.u32, esp);
        uint32_t code = 0;
        try { g.call("fails", {7}); } catch (const Exit& e) { code = e.code; }
        CHECK_EQ(code, 7u);
    } catch (const std::exception& e) {
        std::printf("  the guest stopped: %s\n", e.what());
        return 1;
    }
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
