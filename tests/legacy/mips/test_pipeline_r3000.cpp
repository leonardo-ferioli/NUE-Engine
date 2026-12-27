// The whole path for the R3000A: a guest that make_pipeline_r3000.cpp assembles, translated by nue_mips_recomp with checked returns and checkpoints, compiled, and run here.
#include "pipeline_r3000.h"

#include "mips/pipeline_checks.hpp"

using namespace nue::legacy::mips::test;

struct MirroredEnv { using Context = R3000Context; using Memory = MirroredMemory; static constexpr Abi abi = Abi::o32; };
using Machine = PipelineMachine<MirroredEnv>;
static constexpr const char* kGuest = NUE_GUEST_DIR_pipeline_r3000 "/pipeline_r3000.nmp";

static int32_t host_add(R3000Context& ctx, int32_t a, int32_t b) { return a + b + int32_t(lo32(ctx.r[16])); }

TEST_CASE(basics) { Machine m(kGuest, r3k_module); check_basics(m); }
TEST_CASE(delay_slots) { Machine m(kGuest, r3k_module); check_delay_slots(m); }
TEST_CASE(recorded_delay_slots) { Machine m(kGuest, r3k_module); check_recorded_delay_slots(m, false); }
TEST_CASE(load_delays) { Machine m(kGuest, r3k_module); check_load_delays(m); }
TEST_CASE(division) { Machine m(kGuest, r3k_module); check_division(m); check_multiplication(m); }
TEST_CASE(unaligned) { Machine m(kGuest, r3k_module); check_unaligned(m); }
TEST_CASE(long_jump) { Machine m(kGuest, r3k_module); check_long_jump(m); }

TEST_CASE(system_calls) {
    Machine m(kGuest, r3k_module);
    m.at_syscall = [](R3000Context& ctx) { set32(ctx.r[2], 0x77); };
    CHECK_EQ(m.call("ask"), 0x77u);
    CHECK_EQ(m.syscalls.size(), size_t(1));
    CHECK_EQ(m.syscalls[0].pc, m["ask"]);
    CHECK_EQ(m.syscalls[0].code, 5u);
    CHECK_EQ(m.syscalls[0].next, m["ask"] + 4);
    CHECK_EQ(m.breaks.size(), size_t(1));
    CHECK_EQ(m.breaks[0].code, 7u << 10);
    CHECK_EQ(m.breaks[0].next, m["ask"] + 8);

    // In the slot of a branch: the host is told where the program goes on.
    CHECK_EQ(m.call("ask_in_slot", 1), 1u);
    CHECK_EQ(m.syscalls.back().pc, m["ask_in_slot"] + 4);
    CHECK_EQ(m.syscalls.back().next, m["ask_in_slot"] + 16);
    CHECK_EQ(m.call("ask_in_slot", 0), 0u);
    CHECK_EQ(m.syscalls.back().next, m["ask_in_slot"] + 8);
    CHECK_EQ(m.syscalls.size(), size_t(3));

    // The host sends the program somewhere else: to the last instruction of the same function.
    m.at_syscall = [&m](R3000Context& ctx) { set32(ctx.r[2], 5); ctx.pc = m["ask"] + 8; };
    CHECK_EQ(m.call("ask"), 5u);
    CHECK_EQ(m.breaks.size(), size_t(1));                                // the break between was not reached
}

TEST_CASE(overflow) {
    Machine m(kGuest, r3k_module);
    CHECK_EQ(m.call("add_checked", 0x7FFFFFFF, 1), 123u);
    CHECK_EQ(m.call("add_checked", 0x80000000u, 0xFFFFFFFFu), 123u);
    CHECK_EQ(m.call("add_checked", 0x7FFFFFFF, -1), 0x7FFFFFFEu);
    CHECK_EQ(m.call("addi_checked", 0x7FFFFFF0), 123u);
    CHECK_EQ(m.call("addi_checked", -100), 0u);
    CHECK_EQ(m.call("sub_checked", 0x80000000u, 1), 123u);
    CHECK_EQ(m.call("sub_checked", 5, 7), 0xFFFFFFFEu);
    CHECK_EQ(m.overflows.size(), size_t(4));
    CHECK_EQ(m.overflows[0].pc, m["add_checked"] + 4);
    CHECK_EQ(m.overflows[0].next, m["add_checked"] + 8);
}

TEST_CASE(coprocessor_0) {
    Machine m(kGuest, r3k_module);
    m.cop0_registers[12] = 0x40000400;
    CHECK_EQ(m.call("status"), 0x40000401u);
    CHECK_EQ(m.cop0_writes.size(), size_t(1));
    CHECK_EQ(m.cop0_writes[0].reg, 12u);
    CHECK_EQ(m.cop0_writes[0].value, uint64_t(0x40000401));
    CHECK_EQ(m.coprocessor.size(), size_t(1));
    CHECK_EQ(m.coprocessor[0].code, 0x42000010u);
    CHECK_EQ(m.coprocessor[0].next, kHostReturn);                        // the slot of `jr ra`: the program goes on at the caller
    m.cop0_registers[13] = 0x24;
    CHECK_EQ(m.call("late_mfc0"), 9u);
    CHECK_EQ(lo32(m.ctx.r[3]), 0x24u);
}

TEST_CASE(geometry_engine) {
    Machine m(kGuest, r3k_module);
    const uint32_t data = m.address_of_data(m.kData);
    m.write<uint32_t>(data, 0xCAFE);
    CHECK_EQ(m.call("geometry", 0x11110000u, 0x2222u, data), 5u);
    CHECK_EQ(m.ctx.cop2_data[1], 0x11110000u);
    CHECK_EQ(m.ctx.cop2_control[31], 0x2222u);
    CHECK_EQ(m.ctx.cop2_data[2], 0xCAFEu);
    CHECK_EQ(m.read<uint32_t>(data + 4), 0x11110000u);
    CHECK_EQ(m.read<uint32_t>(data + 8), 0xCAFEu);
    CHECK_EQ(lo32(m.ctx.r[3]), 0x2222u);
    CHECK_EQ(m.cop2_commands.size(), size_t(1));
    CHECK_EQ(m.cop2_commands[0], 0x0180001u);
}

TEST_CASE(guest_time) {
    Machine m(kGuest, r3k_module);
    const auto cost = [&m](const char* name, uint32_t a, uint32_t b = 0) { const uint64_t before = m.clock.now(); m.call(name, a, b); return m.clock.now() - before; };
    CHECK_EQ(cost("turns", 1), uint64_t(5));
    CHECK_EQ(cost("turns", 1000), uint64_t(3002));
    CHECK_EQ(cost("uneven", 1), uint64_t(4));
    CHECK_EQ(cost("uneven", 0), uint64_t(10));
    CHECK_EQ(cost("divides", 100, 7), uint64_t(39));
    CHECK_EQ(m.checkpoints, 0u);                                         // nothing was due

    // An event comes while the guest waits for memory to change.
    const uint32_t flag = m.address_of_data(m.kData);
    m.write<uint32_t>(flag, 0);
    Event change([&](uint64_t) { m.write<uint32_t>(flag, 1234); });
    m.clock.after(change, 5000);
    const uint64_t due = change.when();
    CHECK_EQ(m.call("wait_flag", flag), 1234u);
    CHECK(m.clock.now() >= due && m.clock.now() < due + 20);
    CHECK_EQ(m.checkpoints, 1u);
}

TEST_CASE(idle_loop) {
    Machine m(kGuest, r3k_module);
    // The host takes the guest out of the loop when the event has come: the loop itself does not count its turns.
    bool rang = false;
    Event bell([&](uint64_t) { rang = true; });
    m.clock.after(bell, 1000000000);
    m.at_checkpoint = [&](R3000Context& ctx) { if (rang) ctx.pc = kHostReturn; };
    const uint64_t due = bell.when();
    m.call("idle");
    CHECK(rang);
    CHECK(m.checkpoints <= 4);
    CHECK(m.clock.now() >= due && m.clock.now() < due + 100);
}

TEST_CASE(addresses) {
    Machine m(kGuest, r3k_module);
    m.device_value = 0x12345678;
    CHECK_EQ(m.call("poke", 0xABCD1234u), 0x12345678u);
    CHECK_EQ(m.devices.size(), size_t(2));
    CHECK(m.devices[0].write && m.devices[0].address == 0x1F801074 && m.devices[0].value == 0x1234 && m.devices[0].bytes == 2);
    CHECK(!m.devices[1].write && m.devices[1].address == 0x1F801070 && m.devices[1].bytes == 4);
    // The same registers through a pointer: the access finds out by itself, in every view.
    m.device_value = 0x8001;
    CHECK_EQ(m.call("peek_halfword", 0xBF801070u), 0xFFFF8001u);
    CHECK_EQ(m.devices.size(), size_t(3));
    CHECK(m.devices[2].address == 0xBF801070 && m.devices[2].bytes == 2);
    const uint32_t data = m.address_of_data(m.kData);
    m.write<uint8_t>(data, 0x90);
    m.write<uint8_t>(data + 1, 0x90);
    CHECK_EQ(m.call("bytes", data ^ 0x20000000), 0xFFFFFF90u);           // the uncached view of the same bytes
    CHECK_EQ(lo32(m.ctx.r[3]), 0x90u);
    CHECK_EQ(m.read<uint8_t>(data + 2), uint8_t(0x20));
    CHECK_EQ(m.devices.size(), size_t(3));
}

TEST_CASE(code_in_another_view) {
    Machine m(kGuest, r3k_module);
    CHECK_EQ(m.call_at(m["add3"] | 0x20000000, 1, 2), 6u);               // a function by the uncached address of its first instruction
    CHECK_EQ(m.call("through_the_other_view"), 2u);                      // a label by its uncached address
    CHECK_EQ(m.calls_to_nowhere, 0u);
}

TEST_CASE(imports) {
    Machine::resolve = [](const ImportStub& i) -> Function<R3000Context>* {
        return !std::strcmp(i.library, "test") && !std::strcmp(i.name, "host \"add\"") && i.id == 7 && i.address == 0x80000100 ? &guest_function<MirroredEnv, &host_add> : nullptr;
    };
    Machine m(kGuest, r3k_module);
    set32(m.ctx.r[16], 100);
    CHECK_EQ(m.call<int32_t>("with_host", 1, 2), 104);
    CHECK_EQ(m.call<int32_t>("to_host", 1, 2), 103);
    m.table.add_imports(r3k_module);
    CHECK_EQ(m.call<int32_t>("apply", 0x80000100u, 1, 2), 103);                // through a pointer to the stub
}

TEST_CASE(overlays) {
    Machine m(kGuest, r3k_module);
    CHECK_EQ(r3k_module.section_count, 3u);
    // Nothing is there yet: the host hears of it, and the call comes back.
    m.call("in_overlay", 1);
    CHECK_EQ(m.calls_to_nowhere, 1u);
    m.load(m.section("ovl_a"), 0x80040000);
    CHECK_EQ(m.call("in_overlay", 1), 101u);
    m.load(m.section("ovl_b"), 0x80040000);
    CHECK_EQ(m.call("in_overlay", 1), 2002u);
    m.load(m.section("ovl_a"), 0x80040000);
    CHECK_EQ(m.call("in_overlay", 2), 102u);
    CHECK_EQ(m.calls_to_nowhere, 1u);
    // What the module says about a section is true of the bytes that are in memory.
    for (uint32_t k = 0; k < r3k_module.section_count; ++k) {
        const CodeSection<R3000Context>& s = r3k_module.sections[k];
        const ProgramSection& from = m.bytes_of(s);
        CHECK_EQ(s.size, uint32_t(from.bytes.size()));
        CHECK(s.hash == code_hash(from.bytes.data(), s.size));
        CHECK(s.key == from.key && s.resumable && !s.placed && !s.relocated_count && s.entry_count > 1);
        for (uint32_t e = 1; e < s.entry_count; ++e) CHECK(s.entries[e - 1].offset + s.entries[e - 1].size <= s.entries[e].offset);
    }
    CHECK(r3k_module.sections[1].hash != r3k_module.sections[2].hash);
}

TEST_CASE(what_the_module_says) {
    CHECK_EQ(r3k_module.version, kCodeModuleVersion);
    CHECK(r3k_module.profile == Profile::r3000a && r3k_module.checked_returns);
    CHECK_STR(r3k_module.name, "pipeline_r3000");
    CHECK_EQ(r3k_module.entry, 0x80010000u);
}

TEST_CASE(hook) {
    Machine m(kGuest, r3k_module);
    CHECK_EQ(m.call("hooked"), 12u);
}

TEST_MAIN_BEGIN
RUN(basics);
RUN(delay_slots);
RUN(recorded_delay_slots);
RUN(load_delays);
RUN(division);
RUN(unaligned);
RUN(long_jump);
RUN(system_calls);
RUN(overflow);
RUN(coprocessor_0);
RUN(geometry_engine);
RUN(guest_time);
RUN(idle_loop);
RUN(addresses);
RUN(code_in_another_view);
RUN(imports);
RUN(overlays);
RUN(what_the_module_says);
RUN(hook);
TEST_MAIN_END
