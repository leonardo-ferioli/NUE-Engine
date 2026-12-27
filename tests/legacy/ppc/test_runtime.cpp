// What the bridges stand on: the function table, the two calling conventions, program folders, fibers.
#include "guest_asm.hpp"
#include "nue_legacy/ppc/abi_750.hpp"
#include "nue_legacy/ppc/abi_cell.hpp"
#include "nue_legacy/ppc/fiber.hpp"
#include "nue_legacy/ppc/guest.hpp"
#include "nue_legacy/ppc/memory.h"
#include "nue_test.h"

#include <stdexcept>
#include <vector>

using namespace nue::legacy::ppc;

namespace {
std::vector<uint8_t> g_memory(1 << 20);
uint8_t* const base = g_memory.data();

struct Stopped : std::runtime_error { using std::runtime_error::runtime_error; };
void throw_it(const char* text) { throw Stopped(text); }

struct Point { be<uint16_t> x, y; be<float> z; };
struct Seen { uint32_t a = 0; uint64_t b = 0; float c = 0; double d = 0; uint32_t x = 0, last = 0, var = 0; double real = 0; } g_seen;
int64_t take(PPCContext750& ctx, uint32_t a, uint64_t b, float c, double d, Point* p, uint32_t, uint32_t, uint64_t, uint32_t ninth, VarArgs750 rest) {
    g_seen = {a, b, c, d, p->x, ninth, rest.get<uint32_t>(), rest.get<double>()};
    p->y = 77;
    return int64_t(ctx.r1.u32) << 32 | 5;
}
double half(double v, int32_t n) { return v / n; }
int32_t mix(int32_t a, float b, uint64_t c, const char* s, int32_t, int32_t, int32_t, int32_t, int16_t ninth, double tenth) { return a + int32_t(b) + int32_t(c) + int32_t(s[1]) + ninth + int32_t(tenth); }

TEST_CASE(table) {
    PPCFunctionTable t(ppc_miss(static_cast<PPCContext750*>(nullptr)));
    const PPCAnyFunction f = ppc_any<PPCContext750>(adapt750<&half>);
    t.set(0xC0000008, f);
    t.set(0x80003100, f);
    CHECK(t.find(0xC0000008) == f && t.find(0x80003100) == f && t.find(0xC000000C) == t.miss() && t.find(0) == t.miss());
    t.clear(0x80000000, 0x10000);
    CHECK(t.find(0x80003100) == t.miss() && t.find(0xC0000008) == f);
    PPCContext750 ctx;
    ppc_clear(ctx, t);
    set_fatal_handler(&throw_it);
    bool stopped = false;
    try { ppc_call(ctx, base, 0x1234); } catch (const Stopped& s) { stopped = std::strstr(s.what(), "00001234") != nullptr; }
    CHECK(stopped);
}
TEST_CASE(convention_750) {
    PPCFunctionTable t(ppc_miss(static_cast<PPCContext750*>(nullptr)));
    t.set(0x100, ppc_any<PPCContext750>(adapt750<&take>));
    t.set(0x104, ppc_any<PPCContext750>(adapt750<&half>));
    PPCContext750 ctx;
    ppc_clear(ctx, t);
    ctx.r1.u64 = 0x8000;
    Point* p = to_host<Point>(base, 0x1000);
    p->x = 300;
    // r3 a, r5:r6 b, f1 c, f2 d, r7 p, r8, r9, then the 64-bit one does not fit in r10 and goes to the stack with everything after it
    const int64_t r = call750<int64_t>(ctx, base, 0x100, 11u, uint64_t(0x1122334455667788), 1.5f, 2.25, p, 0u, 0u, uint64_t(9), 99u, 1234u, 6.5);
    CHECK_EQ(uint32_t(r), 5u);
    CHECK_EQ(g_seen.a, 11u);
    CHECK_EQ(g_seen.b, 0x1122334455667788ull);
    CHECK_EQ(g_seen.c, 1.5f);
    CHECK_EQ(g_seen.d, 2.25);
    CHECK_EQ(g_seen.x, 300u);
    CHECK_EQ(g_seen.last, 99u);
    CHECK_EQ(g_seen.var, 1234u);
    CHECK_EQ(g_seen.real, 6.5);
    CHECK_EQ(uint32_t(p->y), 77u);
    CHECK_EQ(base[0x1002], 0);
    CHECK_EQ(base[0x1003], 77);                                        // big-endian
    CHECK_EQ(ctx.r1.u32, 0x8000u);
    CHECK_EQ(call750<double>(ctx, base, 0x104, 9.0, 2), 4.5);
}
TEST_CASE(convention_cell) {
    PPCFunctionTable t(ppc_miss(static_cast<PPCContextCell*>(nullptr)));
    t.set(0x200, ppc_any<PPCContextCell>(adapt_cell<&mix>));
    PPCContextCell ctx;
    ppc_clear(ctx, t);
    ctx.r1.u64 = 0x8000;
    ctx.r2.u64 = 0x42;
    Descriptor* d = to_host<Descriptor>(base, 0x1100);
    d->code = 0x200;
    d->toc = 0x9999;
    char* s = to_host<char>(base, 0x1200);
    std::memcpy(s, "\1\2", 3);
    CHECK_EQ(call_cell<int32_t>(ctx, base, 0x1100, -5, 3.0f, uint64_t(10), s, 0, 0, 0, 0, int16_t(-7), 100.0), -5 + 3 + 10 + 2 - 7 + 100);
    CHECK_EQ(ctx.r3.s64, int64_t(103));
    CHECK(ctx.r1.u64 == 0x8000 && ctx.r2.u64 == 0x42);
}
TEST_CASE(va_list_750) {
    VaListTag750* l = to_host<VaListTag750>(base, 0x2000);
    l->gpr = 2;
    l->fpr = 7;
    l->registers = 0x2100;
    l->overflow = 0x2200;
    for (uint32_t k = 0; k < 8; ++k) { to_be<uint32_t>(base + 0x2100 + 4 * k, 100 + k); to_be<double>(base + 0x2120 + 8 * k, 0.5 * k); }
    to_be<uint32_t>(base + 0x2200, 555);
    to_be<double>(base + 0x2208, 9.25);
    VaList750 v(base, l);
    CHECK_EQ(v.word(), 102u);
    CHECK_EQ(v.doubleword(), uint64_t(104) << 32 | 105);               // the register in between is skipped
    CHECK_EQ(v.real(), 3.5);
    CHECK_EQ(v.word(), 106u);
    CHECK_EQ(v.word(), 107u);
    CHECK_EQ(v.word(), 555u);
    CHECK_EQ(v.real(), 9.25);
}
TEST_CASE(program_folder) {
    Program p;
    p.name = "guest";
    p.cpu = Cpu::Espresso;
    p.entry = 0x02000000;
    p.r2 = 0x10008000;
    p.sections.push_back({".text", 0x02000000, 8, true, false, {1, 2, 3, 4, 5, 6, 7, 8}});
    p.sections.push_back({"small data", 0x10000000, 64, false, true, {9}});
    p.functions.push_back({0x02000000, kPpcAbsolute, 8, "a name"});
    p.functions.push_back({0x02000004, kPpcAbsolute, 0, ""});
    p.imports.push_back({0xC0000008, "coreinit", "OSReport", 0, false});
    p.imports.push_back({0xC0000010, "sys", "", 0x744680A2, true});
    p.targets.push_back({0x02000004, kPpcAbsolute, 0xC0000008, kPpcAbsolute, 10});
    p.pointers.push_back({0x10000000, kPpcAbsolute, 0x02000004, kPpcAbsolute});
    const auto folder = std::filesystem::temp_directory_path() / "nue_test_legacy_ppc_program";
    std::string error;
    CHECK(save(p, folder, &error));
    Program q;
    CHECK(load(folder, q, &error));
    std::printf("  %s\n", error.c_str());
    CHECK(q.name == "guest" && q.cpu == Cpu::Espresso && q.entry == p.entry && q.r2 == p.r2 && q.sections.size() == 2 && q.functions.size() == 2 && q.imports.size() == 2);
    CHECK(q.sections[0].bytes == p.sections[0].bytes && q.sections[1].name == "small data" && q.sections[1].size == 64 && q.sections[1].bytes.size() == 1 && q.sections[1].write);
    CHECK(q.functions[0].name == "a name" && q.functions[1].name.empty() && q.imports[0].name == "OSReport" && q.imports[1].id == 0x744680A2 && q.imports[1].data && q.imports[1].name.empty());
    CHECK(q.targets.size() == 1 && q.targets[0].target == 0xC0000008 && q.pointers.size() == 1 && q.pointers[0].target == 0x02000004);
    CHECK_EQ(code_hash(p), code_hash(q));
    CHECK(p.bytes(0x02000004, 4).size() == 4 && p.bytes(0x02000006, 4).empty() && p.find(0x10000020) && !p.find(0x10000040));
    std::error_code code;
    std::filesystem::remove_all(folder, code);
    CHECK(!load(folder, q, &error));
}
// Where a branch goes by the word in memory, for the ones a game's own linker completes.
TEST_CASE(linked_branches) {
    const auto goes = [](uint32_t at, uint32_t word) { to_be<uint32_t>(base + at, word); return ppc_linked_target(base, at); };
    CHECK_EQ(goes(0x3000, 0x48000101), 0x3100u);                       // bl
    CHECK_EQ(goes(0x3000, 0x4BFFFFF0), 0x2FF0u);                       // b, backwards
    CHECK_EQ(goes(0x3000, 0x48000102), 0x100u);                        // ba
    CHECK_EQ(goes(0x3000, 0x4182FFF0), 0x2FF0u);                       // beq, backwards
    CHECK_EQ(goes(0x3000, 0x41820010), 0x3010u);
}
HostFiber *g_main, *g_other;
int g_steps;
TEST_CASE(fibers) {
    g_main = fiber_from_thread();
    g_other = fiber_create(256 * 1024, [](void* argument) { for (;;) { g_steps += *static_cast<int*>(argument); fiber_switch(g_other, g_main); } }, new int(3));
    CHECK(g_main && g_other);
    fiber_switch(g_main, g_other);
    fiber_switch(g_main, g_other);
    CHECK_EQ(g_steps, 6);
    fiber_destroy(g_other);
    fiber_end_thread(g_main);
}
}  // namespace

TEST_MAIN_BEGIN
RUN(table);
RUN(convention_750);
RUN(convention_cell);
RUN(va_list_750);
RUN(program_folder);
RUN(linked_branches);
RUN(fibers);
TEST_MAIN_END
