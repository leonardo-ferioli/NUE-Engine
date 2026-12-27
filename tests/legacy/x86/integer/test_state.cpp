// The flags as a value, the interrupt flag and the machine that hears of it, pushad and popad, enter, bound, arpl, a return that is a jump.
#include "ops.hpp"

#include "nue_legacy/x86/host_call.hpp"

#include <string>

using namespace ops_test;

struct Listener final : Machine {
    std::string heard;
    void interrupts(X86Context& ctx, bool enabled) override { heard += enabled ? '+' : '-'; if (((ctx.eflags & X86_IF) != 0) != enabled) heard += '?'; }
    uint64_t rdtsc(X86Context&) override { return 0x1234567890ABCDEFull; }
    void unknown_call(X86Context&, uint32_t target) override { heard += target == 0x300 ? "unknown" : "other"; }
};

TEST_CASE(flags) {
    Listener machine;
    Bed bed(0x1000, &machine);
    X86Context& c = bed.ctx;
    c.esp.u32 = 0x800;
    for (const uint32_t v : {0u, uint32_t(X86_ARITHMETIC), uint32_t(X86_CF | X86_OF), uint32_t(X86_ZF | X86_PF), uint32_t(X86_SF | X86_AF)}) {
        X86Flags f = unpack(v);
        x86_pushf<uint32_t>(c, bed.base(), f);
        CHECK_EQ(x86_ram_load<uint32_t>(bed.base(), 0x7FC), v | X86_IF | 2);
        x86_lahf(c, f);
        CHECK_EQ(unsigned(c.eax.h), (v & 0xD5) | 2);
        f = unpack(~v & X86_ARITHMETIC);
        x86_sahf(c, f);
        CHECK_EQ(pack(f), (v & 0xD5) | (~v & X86_OF));                                             // OF is not in ah
        x86_popf<uint32_t>(c, bed.base(), f);
        CHECK_EQ(pack(f), v);
        CHECK_EQ(c.esp.u32, 0x800u);
    }
    CHECK(machine.heard.empty());                                                                  // the interrupt flag never changed
    // pushfd, cli, popfd: a critical section
    X86Flags f;
    x86_pushf<uint32_t>(c, bed.base(), f);
    x86_set_interrupts(c, false);
    x86_set_interrupts(c, false);
    CHECK(machine.heard == "-" && !(c.eflags & X86_IF));
    x86_popf<uint32_t>(c, bed.base(), f);
    CHECK(machine.heard == "-+" && (c.eflags & X86_IF));
    // AC and ID stay as they are written: how a program asks for a 486 and for cpuid. The trap flag does not; DF is current at once.
    x86_push32(c, bed.base(), 0xFFFFFFFF);
    x86_popf<uint32_t>(c, bed.base(), f);
    CHECK_EQ(c.eflags, 0x00247ED7u);
    CHECK_EQ(pack(f), uint32_t(X86_ARITHMETIC));
    x86_push16(c, bed.base(), 0);
    x86_popf<uint16_t>(c, bed.base(), f);
    CHECK_EQ(c.eflags, 0x00240002u);
    CHECK(machine.heard == "-+-" && c.esp.u32 == 0x800);
}

TEST_CASE(stack) {
    Bed bed(0x1000);
    X86Context& c = bed.ctx;
    for (unsigned n = 0; n < 8; ++n) c.r[n].u32 = 0x11111111 * (n + 1);
    c.esp.u32 = 0x800;
    x86_pusha<uint32_t>(c, bed.base());
    CHECK_EQ(c.esp.u32, 0x7E0u);
    CHECK_EQ(x86_ram_load<uint32_t>(bed.base(), 0x7FC), 0x11111111u);                               // eax first, at the top
    CHECK_EQ(x86_ram_load<uint32_t>(bed.base(), 0x7EC), 0x800u);                                    // esp as it was
    CHECK_EQ(x86_ram_load<uint32_t>(bed.base(), 0x7E0), 0x88888888u);
    x86_ram_store<uint32_t>(bed.base(), 0x7EC, 0xBAD);
    for (unsigned n = 0; n < 8; ++n) if (n != X86_ESP) c.r[n].u32 = 0;
    x86_popa<uint32_t>(c, bed.base());
    bool all = c.esp.u32 == 0x800;
    for (unsigned n = 0; n < 8; ++n) if (n != X86_ESP) all &= c.r[n].u32 == 0x11111111 * (n + 1);
    CHECK(all);
    x86_pusha<uint16_t>(c, bed.base());
    CHECK_EQ(c.esp.u32, 0x7F0u);
    for (unsigned n = 0; n < 8; ++n) if (n != X86_ESP) c.r[n].u32 = 0xFFFF0000;
    x86_popa<uint16_t>(c, bed.base());
    CHECK(c.eax.u32 == 0xFFFF1111 && c.edi.u32 == 0xFFFF8888 && c.esp.u32 == 0x800);

    // enter 0x20, 0 and enter 0x20, 3: a frame, and one that knows two enclosing frames
    c.ebp.u32 = 0x900;
    x86_ram_store<uint32_t>(bed.base(), 0x8FC, 0xAAAA);
    x86_ram_store<uint32_t>(bed.base(), 0x8F8, 0xBBBB);
    x86_enter<uint32_t>(c, bed.base(), 0x20, 0);
    CHECK(c.ebp.u32 == 0x7FC && c.esp.u32 == 0x7DC);
    CHECK_EQ(x86_ram_load<uint32_t>(bed.base(), 0x7FC), 0x900u);
    c.esp.u32 = 0x800; c.ebp.u32 = 0x900;
    x86_enter<uint32_t>(c, bed.base(), 0x20, 3);
    CHECK(c.ebp.u32 == 0x7FC && c.esp.u32 == 0x7F0 - 0x20);
    CHECK_EQ(x86_ram_load<uint32_t>(bed.base(), 0x7F8), 0xAAAAu);
    CHECK_EQ(x86_ram_load<uint32_t>(bed.base(), 0x7F4), 0xBBBBu);
    CHECK_EQ(x86_ram_load<uint32_t>(bed.base(), 0x7F0), 0x7FCu);
}

static int t_calls = 0;
static void counted(X86Context& __restrict, uint8_t*) { ++t_calls; }

TEST_CASE(returns) {
    Listener machine;
    Bed bed(0x1000, &machine);
    bed.functions.set(0x200, &counted);
    const auto bytes = [&](uint32_t at, std::initializer_list<int> v) { for (const int b : v) bed.memory[at++] = uint8_t(b); };
    bytes(0x100, {0xE8, 1, 2, 3, 4});                                   // call rel32
    bytes(0x140, {0xFF, 0xD0});                                         // call eax
    bytes(0x180, {0xFF, 0x15, 1, 2, 3, 4});                             // call [disp32]
    bytes(0x1C0, {0xFF, 0x75, 8});                                      // push [ebp + 8]: not a call
    for (const uint32_t place : {0x105u, 0x142u, 0x186u, kReturnToHost}) x86_return_to(bed.ctx, bed.base(), place);
    CHECK(t_calls == 0 && machine.heard.empty());                       // moved return addresses: nothing to do
    x86_return_to(bed.ctx, bed.base(), 0x200);
    CHECK_EQ(t_calls, 1);
    x86_return_to(bed.ctx, bed.base(), 0x300);
    CHECK_STR(machine.heard.c_str(), "unknown");
    x86_return_to(bed.ctx, bed.base(), 0x1C3);
    CHECK_STR(machine.heard.c_str(), "unknownother");
}

TEST_CASE(others) {
    Listener machine;
    Bed bed(0x1000, &machine);
    X86Context& c = bed.ctx;
    x86_rdtsc(c);
    CHECK(c.edx.u32 == 0x12345678 && c.eax.u32 == 0x90ABCDEF);
    x86_ram_store<int32_t>(bed.base(), 0x100, -2);
    x86_ram_store<int32_t>(bed.base(), 0x104, 5);
    const auto out = [&](int32_t i) { return x86_out_of_bounds<uint32_t>(c, bed.base(), 0x100, uint32_t(i)); };
    CHECK(out(-3) && !out(-2) && !out(5) && out(6));
    X86Flags f;
    CHECK_EQ(unsigned(x86_arpl<X86_ARITHMETIC>(f, 0x0010, 0x001B)), 0x13u);
    CHECK_EQ(f.zf, 1u);
    CHECK_EQ(unsigned(x86_arpl<X86_ARITHMETIC>(f, 0x0013, 0x0008)), 0x13u);
    CHECK_EQ(f.zf, 0u);
    x86_sfence();
}

TEST_MAIN_BEGIN
    RUN(flags);
    RUN(stack);
    RUN(returns);
    RUN(others);
TEST_MAIN_END
