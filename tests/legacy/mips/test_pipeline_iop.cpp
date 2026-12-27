// The PlayStation 2's I/O processor: checked returns without checkpoints. What the delay slots, the load delay and the divisions must give was recorded on one (pipeline_checks.hpp).
#include "pipeline_iop.h"

#include "mips/pipeline_checks.hpp"

using namespace nue::legacy::mips::test;

struct IopEnv { using Context = R3000Context; using Memory = FlatMemory; static constexpr Abi abi = Abi::o32; };
using Machine = PipelineMachine<IopEnv>;
static constexpr const char* kGuest = NUE_GUEST_DIR_pipeline_iop "/pipeline_iop.nmp";

TEST_CASE(calls_and_loops) { Machine m(kGuest, ::module); check_basics(m); }
TEST_CASE(slots) { Machine m(kGuest, ::module); check_delay_slots(m); check_recorded_delay_slots(m, false); }
TEST_CASE(loads) { Machine m(kGuest, ::module); check_load_delays(m); check_unaligned(m); }
TEST_CASE(numbers) { Machine m(kGuest, ::module); check_division(m); check_multiplication(m); }
TEST_CASE(left_from_deep_inside) { Machine m(kGuest, ::module); check_long_jump(m); }
TEST_CASE(what_the_host_hears) { Machine m(kGuest, ::module); check_calls_to_the_host(m); }

// A guest function called like one of the C library: the host's copy is still the host's (std::memcpy is what every load and store here is made of), and both do their work.
TEST_CASE(names_of_the_host) {
    Machine m(kGuest, ::module);
    const uint32_t from = Machine::kData, to = from + 0x100;
    for (uint32_t k = 0; k < 13; ++k) m.write<uint8_t>(from + k, uint8_t(k * 17));
    CHECK_EQ(m.call("memcpy", to, from, 13), to);
    CHECK(!std::memcmp(m.base() + to, m.base() + from, 13));
    char text[8] = {};
    void* (*volatile host)(void*, const void*, size_t) = &std::memcpy;
    CHECK(host(text, "host", 5) == text && !std::strcmp(text, "host"));
    m.cop0_registers[15] = 0x1F;
    CHECK_EQ(m.call("main"), 0x1Fu);
    CHECK(::module.profile == Profile::iop);
}

// A port replaces a function by defining it: every call of the guest reaches this one, and the guest's own stays callable. (triangle calls itself.)
static unsigned g_replaced = 0;
extern "C" void triangle(R3000Context& __restrict ctx, uint8_t* base) {
    ++g_replaced;
    triangle_original(ctx, base);
}
TEST_CASE(a_function_replaced_by_the_port) {
    Machine m(kGuest, ::module);
    g_replaced = 0;
    CHECK_EQ(m.call("triangle", 10), 55u);
    CHECK_EQ(g_replaced, 10u);
}

TEST_MAIN_BEGIN
RUN(calls_and_loops);
RUN(slots);
RUN(loads);
RUN(numbers);
RUN(left_from_deep_inside);
RUN(what_the_host_hears);
RUN(names_of_the_host);
RUN(a_function_replaced_by_the_port);
TEST_MAIN_END
