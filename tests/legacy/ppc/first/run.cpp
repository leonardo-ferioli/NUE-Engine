// Runs the first guest in an arena, for either kind of processor.
#include "guest.h"
#include "nue_legacy/ppc/abi_750.hpp"
#include "nue_legacy/ppc/abi_cell.hpp"
#include "nue_legacy/ppc/guest.hpp"
#include "nue_test.h"

using namespace nue::legacy;
using namespace nue::legacy::ppc;

namespace {
Program g_program;
std::unique_ptr<ArenaMemory> g_memory;
uint8_t* base;
uint32_t g_reported, g_syscall;

uint32_t report(uint32_t v) { g_reported = v; return v + 1; }
template <class R, class... A> R call(PPCContextCell& c, uint32_t address, A... a) { return call_cell_code<R>(c, base, address, 0x1234, a...); }
template <class R, class... A> R call(PPCContext750& c, uint32_t address, A... a) { return call750<R>(c, base, address, a...); }
[[maybe_unused]] PPCAnyFunction host_report(PPCContextCell*) { return ppc_any<PPCContextCell>(adapt_cell<&report>); }
[[maybe_unused]] PPCAnyFunction host_report(PPCContext750*) { return ppc_any<PPCContext750>(adapt750<&report>); }

uint32_t at(const char* name) {
    for (const FunctionSeed& f : g_program.functions) if (f.name == name) return f.address;
    return 0;
}

TEST_CASE(everything) {
    ArenaConfig config;
    config.alloc_begin = 0x20000000;
    config.alloc_end = 0x70000000;
    g_memory = ArenaMemory::create(config);
    CHECK(g_memory != nullptr);
    if (!g_memory) return;
    base = g_memory->base();
    CHECK_EQ(place(*g_memory, g_program), NUE_OK);
    CHECK_EQ(g_memory->commit(0x80100000, 0x10000, kPageReadWrite), NUE_OK);
    CHECK_EQ(guest_module.code_hash, code_hash(g_program));

    PPCContext* const none = nullptr;
    PPCFunctionTable table(ppc_miss(none));
    ppc_add_module(table, guest_module);
    table.set(0xC0000008, host_report(none));
    PPCHooks<PPCContext> hooks = PPCHooks<PPCContext>::defaults();
    hooks.syscall = [](PPCContext& c, uint8_t*) { g_syscall = c.r11.u32; c.r3.u64 = 0x55; };
    PPCContext ctx;
    ppc_clear(ctx, table, hooks);
    ctx.r1.u64 = 0x8010FF00;

    CHECK_EQ(call<uint32_t>(ctx, at("sum"), 0x80010000u, 5u), 15u);
    CHECK_EQ(call<uint32_t>(ctx, at("fold"), 0x80010000u, 4u, at("add")), 10u);
    CHECK_EQ(call<uint32_t>(ctx, at("twice"), 7u, 100u), 208u);
    CHECK_EQ(g_reported, 207u);
    CHECK_EQ(call<uint32_t>(ctx, at("ask")), 0x55u);
    CHECK_EQ(g_syscall, 403u);
    CHECK_EQ(ctx.r1.u32, 0x8010FF00u);
}
}  // namespace

int main(int argc, char** argv) {
    std::string error;
    if (argc != 2 || !load(std::filesystem::path(argv[1]) / "program", g_program, &error)) return std::fprintf(stderr, "%s\n", error.c_str()), 1;
    everything();
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
