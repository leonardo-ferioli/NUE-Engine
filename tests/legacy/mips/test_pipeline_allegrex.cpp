// The PSP's processor, whole numbers only: a module of two sections that is loaded where it was linked and then somewhere else, with imports and checkpoints.
#include "pipeline_allegrex.h"

#include "mips/pipeline_checks.hpp"

using namespace nue::legacy::mips::test;

struct PspEnv { using Context = AllegrexContext; using Memory = FlatMemory; static constexpr Abi abi = Abi::eabi32; };
using Machine = PipelineMachine<PspEnv>;
static constexpr const char* kGuest = NUE_GUEST_DIR_pipeline_allegrex "/pipeline_allegrex.nmp";

static void place(Machine& m, uint32_t code, uint32_t data) {
    m.load(m.section(".text"), code);
    m.load(m.section(".data"), data);
    m.relocate();
}

static void whole_module(Machine& m, uint32_t code, uint32_t data) {
    place(m, code, data);
    CHECK_EQ(m["sum"], code);
    CHECK_EQ(psp_placed[0], code);
    CHECK_EQ(psp_placed[1], data);
    // Wherever it is, the bytes in memory are known by the hash that leaves out what the loader changed.
    for (const char* name : {".text", ".data"}) {
        const CodeSection<AllegrexContext>& s = m.section(name);
        CHECK(s.hash == code_hash(m.base() + *s.placed, s.size, s.relocated, s.relocated_count));
        CHECK(!s.resumable);
    }
    CHECK(m.section(".text").relocated_count > 6);
    check_basics(m);                                                     // a jump table and calls through pointers among them
    check_delay_slots(m);                                                // and the return address as a number
    check_unaligned(m);
    CHECK_EQ(m.call("data_word"), 0x12345678u);
    CHECK_EQ(m.call("data_address"), data + 0x9000);
    m.call("store_data_word", 77);
    CHECK_EQ(m.read<uint32_t>(data + 0x9000), 77u);
    CHECK_EQ(m.call("data_word"), 77u);
    CHECK_EQ(m.call("through_pointer"), 42u);
    CHECK_EQ(m.calls_to_nowhere, 0u);
}

TEST_CASE(where_it_was_linked) { Machine m(kGuest, psp_module); whole_module(m, 0x10000, 0x30000); }
TEST_CASE(somewhere_else) {
    Machine m(kGuest, psp_module);
    whole_module(m, 0x50000, 0x71800);
    CHECK(m.table.find(0x10000) == nullptr);                             // it is not where it was any more
    whole_module(m, 0x24000, 0x80010);
}

TEST_CASE(whole_numbers) {
    Machine m(kGuest, psp_module);
    check_signed_division(m);
    check_multiplication(m);
    const Quotient quotients[] = {{53, 2, 1, 0x1A}, {0xFFFFFFFF, 1, 0, 0xFFFFFFFF}, {0x80000000, 0xFFFFFFFF, 0x80000000, 0},
                                  {5, 0, 5, 0xFFFF}, {0, 0, 0, 0xFFFF}, {0xFFFF, 0, 0xFFFF, 0xFFFF}, {0x10000, 0, 0x10000, 0xFFFFFFFF}};     // by zero: this processor's own answer
    for (const Quotient& q : quotients) check_quotient(m, "divu", q);
    CHECK_EQ(m.call("choose", 1, 10, 20), 10u);
    CHECK_EQ(m.call("choose", 0, 10, 20), 20u);
    CHECK_EQ(m.call("choose_other", 1, 10, 20), 20u);
    CHECK_EQ(m.call("choose_other", 0, 10, 20), 10u);
}

static int32_t eight(int32_t a, int32_t b, int32_t c, int32_t d, int32_t e, int32_t f, int32_t g, int32_t h) { return a + 10 * b + 100 * c + 1000 * d + 10000 * e + 100000 * f + 1000000 * g + 10000000 * h; }
TEST_CASE(imports) {
    Machine::resolve = [](const ImportStub& i) -> Function<AllegrexContext>* { return i.id == 0x12345678 && !std::strcmp(i.library, "sceTest") && !i.name[0] ? &guest_function<PspEnv, &eight> : nullptr; };
    Machine m(kGuest, psp_module);
    place(m, 0x50000, 0x71800);
    CHECK_EQ(m.call<int32_t>("asks_the_system", 1, 2, 3, 4, 5, 6, 7, 8), 87654322);
    CHECK(m.syscalls.empty());                                           // the stub is not code of the program
}

TEST_CASE(links_and_traps) {
    Machine m(kGuest, psp_module);
    place(m, 0x24000, 0x40000);
    check_calls_to_the_host(m);
    check_linked(m);
    CHECK(m.syscalls.size() == 2 && m.syscalls[0].pc == m["increment_interrupted"] + 4);                              // where the code is, not where it was linked
    check_traps<uint32_t, int32_t>(m);
}

TEST_CASE(checkpoints) {
    Machine m(kGuest, psp_module);
    unsigned bells = 0;
    Event bell([&](uint64_t when) { ++bells; m.clock.at(bell, when + 1000); });
    m.clock.after(bell, 1000);
    const uint64_t before = m.clock.now();
    set32(m.ctx.r[2], 0);
    CHECK_EQ(m.call("spin", 10000), 9999u);
    CHECK_EQ(m.clock.now() - before, uint64_t(30002));                   // three instructions a turn (the slot costs its cycle when it is skipped, too), and two
    CHECK(bells >= 29 && bells <= 30);
    CHECK_EQ(m.checkpoints, bells);
    m.clock.cancel(bell);
}

TEST_MAIN_BEGIN
RUN(where_it_was_linked);
RUN(somewhere_else);
RUN(whole_numbers);
RUN(imports);
RUN(links_and_traps);
RUN(checkpoints);
TEST_MAIN_END
