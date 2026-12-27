// Stores to the write-gather pipe arrive in ctx.pipe, in order, as the bytes the memory would have got, and touch no memory. Immediates that a relocation fills
// follow the place of the module's section.
#include "guest.h"
#include "memory/marked.hpp"
#include "nue_test.h"

#include <initializer_list>
#include <memory>
#include <string>

using namespace nue::legacy::ppc;

uint32_t guest_bases[4];

namespace {
PPCFunctionTable* g_table;
std::string g_sent;                                                     // what the bridge got when the pipe was full

void full(PPCContext& c, uint8_t*) {
    CHECK(c.pipe->count >= 32 && c.pipe->count <= sizeof c.pipe->bytes);
    g_sent.append(reinterpret_cast<const char*>(c.pipe->bytes), 32);
    c.pipe->count -= 32;
    std::memmove(c.pipe->bytes, c.pipe->bytes + 32, c.pipe->count);
}
bool holds(const PPCPipe& p, std::initializer_list<int> bytes) {
    uint32_t n = 0;
    for (const int b : bytes) if (n >= p.count || p.bytes[n++] != uint8_t(b)) return false;
    return n == p.count;
}

struct Guest {
    PPCHooks<PPCContext> hooks = PPCHooks<PPCContext>::defaults();
    PPCContext c;
    PPCPipe pipe;
    Guest() {
        hooks.pipe_full = &full;
        ppc_clear(c, *g_table, hooks);
        c.pipe = &pipe;
        c.r3.u64 = 0xEEEEEEEE11223344ull;
        c.r4.u64 = 0xCC010000;
        c.r5.u64 = 0xFFFF8000;
        c.r30.u64 = 0xA0A1A2A3;
        c.r31.u64 = 0xB0B1B2B3;
        c.f3.f64 = 1.5;
        c.f3.ps1 = 7.0;
    }
    // Without memory: a store that is not one to the pipe would go through a null pointer.
    void call(Marked m) { ppc_call(c, static_cast<uint8_t*>(nullptr), marked_function(m)); }
};

TEST_CASE(every_store) {
    const auto after = [](Marked m, std::initializer_list<int> bytes) { Guest g; g.call(m); return holds(g.pipe, bytes); };
    CHECK(after(kStb, {0x44}));
    CHECK(after(kSth, {0x33, 0x44}));
    CHECK(after(kStw, {0x11, 0x22, 0x33, 0x44}));
    CHECK(after(kStwx, {0x11, 0x22, 0x33, 0x44}));
    CHECK(after(kSthbrx, {0x44, 0x33}));
    CHECK(after(kStwbrx, {0x44, 0x33, 0x22, 0x11}));
    CHECK(after(kStfs, {0x3F, 0xC0, 0, 0}));                            // a single, and of the first half
    CHECK(after(kStfd, {0x3F, 0xF8, 0, 0, 0, 0, 0, 0}));
    CHECK(after(kStfiwx, {0, 0, 0, 0}));
    CHECK(after(kStmw, {0xA0, 0xA1, 0xA2, 0xA3, 0xB0, 0xB1, 0xB2, 0xB3}));
    CHECK(after(kStswi, {0xA0, 0xA1, 0xA2, 0xA3, 0xB0, 0xB1, 0xB2, 0xB3, 0, 0, 0}));                       // eleven bytes: r30, r31 and three of r0
    Guest g;
    g.c.xer.count = 6;
    g.call(kStswx);
    CHECK(holds(g.pipe, {0xA0, 0xA1, 0xA2, 0xA3, 0xB0, 0xB1}));
    for (const Marked m : {kStwu, kStwux}) {                            // the address is written back all the same
        Guest u;
        u.call(m);
        CHECK(holds(u.pipe, {0x11, 0x22, 0x33, 0x44}));
        CHECK_EQ(u.c.r4.u32, 0xCC008000u);
    }
}
TEST_CASE(a_stream) {
    Guest g;
    g.c.f1.f64 = -2.0;
    g.c.f2.f64 = 0.5;
    g_sent.clear();
    for (int n = 0; n < 5; ++n) g.call(kVertex);                        // 5 vertices of 16 bytes: two and a half times the 32 bytes of the pipe
    CHECK_EQ(g_sent.size(), size_t(64));
    CHECK_EQ(g.pipe.count, 16u);
    g_sent.append(reinterpret_cast<const char*>(g.pipe.bytes), g.pipe.count);
    const std::string vertex("\xC0\x00\x00\x00\x3F\x00\x00\x00\x3F\xC0\x00\x00\x11\x22\x33\x44", 16);
    for (size_t n = 0; n < 5; ++n) CHECK(g_sent.compare(n * 16, 16, vertex) == 0);
}
TEST_CASE(relocated) {
    const auto memory = std::make_unique<uint8_t[]>(0x40000);
    for (const uint32_t place : {0x10000u, 0x23456540u & 0x3FFFFu}) {   // the module is linked at one place, and then at another
        guest_bases[2] = place;
        const uint32_t at = place + kRelocatedOffset;
        std::memset(memory.get(), 0, 0x40000);
        ppc_store_frame<uint32_t>(memory.get(), at, 0x01020304);
        Guest g;
        const auto call = [&](Marked m) { ppc_call(g.c, memory.get(), marked_function(m)); };
        call(kReadRelocated);
        CHECK_EQ(g.c.r3.u32, 0x01020304u);
        CHECK_EQ(g.c.r7.u32, at);
        CHECK_EQ(g.c.r8.u32, 0x0304u);
        g.c.r3.u64 = 0xCAFE;
        call(kWriteRelocated);
        CHECK_EQ(ppc_load_frame<uint32_t>(memory.get(), at), 0xCAFEu);
        CHECK_EQ(g.c.r6.u32, at);
        g.c.r4.u64 = g.c.r8.u64 = 0;
        g.c.r5.u64 = 0xFFFFFFFF;
        call(kLogicRelocated);
        CHECK_EQ(g.c.r3.u32, at);                                       // _HI and ori
        CHECK_EQ(g.c.r4.u32, at & 0xFFFF0000u);
        CHECK_EQ(g.c.r5.u32, at & 0xFFFFu);
        CHECK_EQ(g.c.cr7.get(), at > (at & 0xFFFFu) ? 4u : 2u);         // an unsigned comparison with the low half
        CHECK_EQ(g.c.r8.u32, at & 0xFFFF0000u);
    }
}
}  // namespace

int main() {
    PPCFunctionTable table(ppc_miss(static_cast<PPCContext*>(nullptr)));
    ppc_add_module(table, guest_module);
    g_table = &table;
    RUN(every_store);
    RUN(a_stream);
    RUN(relocated);
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
