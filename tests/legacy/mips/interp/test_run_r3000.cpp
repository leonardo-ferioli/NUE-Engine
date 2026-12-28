// The PlayStation's program of test_pipeline_r3000, interpreted: with every function interpreted, and with half of them translated. What it must give is the same, and comes from the same places (mips/pipeline_checks.hpp:
// the consoles' answers recorded by ps2autotests, and the source of each function). And what only the interpreter has: code that nobody translated, places where no code may be, loops that wait.
#include "pipeline_r3000.h"

#include "mips/pipeline_checks.hpp"
#include "mixed_machine.hpp"

using namespace nue::legacy::mips::test;

namespace {
struct MirroredEnv { using Context = R3000Context; using Memory = MirroredMemory; static constexpr Abi abi = Abi::o32; };
using Mixed = MixedMachine<MirroredEnv>;
using Machine = PipelineMachine<MirroredEnv>;
constexpr const char* kGuest = NUE_GUEST_DIR_pipeline_r3000 "/pipeline_r3000.nmp";
constexpr uint32_t kFree = 0x800E1000;                                    // a place in memory for code of the test

std::unique_ptr<Mixed> make(Way way) { return std::make_unique<Mixed>(kGuest, r3k_module, way); }
template <class Checks> void every(Checks&& checks) { every_way(make, checks); }
}  // namespace

TEST_CASE(basics) { every([](Machine& m) { check_basics(m); }); }
TEST_CASE(delay_slots) { every([](Machine& m) { check_delay_slots(m); check_recorded_delay_slots(m, false); }); }
TEST_CASE(load_delays) { every([](Machine& m) { check_load_delays(m); }); }
TEST_CASE(numbers) { every([](Machine& m) { check_division(m); check_multiplication(m); check_unaligned(m); }); }
TEST_CASE(long_jump) { every([](Machine& m) { check_long_jump(m); }); }

TEST_CASE(calls_to_the_host) {
    every([](Machine& m) {
        check_calls_to_the_host(m);
        // The host sends the program somewhere else: to the last instructions of the same function.
        m.at_syscall = [&m](R3000Context& ctx) { set32(ctx.r[2], 5); ctx.pc = m["ask"] + 8; };
        CHECK_EQ(m.call("ask"), 5u);
        CHECK(m.breaks.empty());
    });
}

TEST_CASE(coprocessor_0) {
    every([](Machine& m) {
        m.cop0_registers[12] = 0x40000400;
        CHECK_EQ(m.call("status"), 0x40000401u);
        CHECK_EQ(m.cop0_writes.size(), size_t(1));
        CHECK(m.cop0_writes[0].reg == 12 && m.cop0_writes[0].value == 0x40000401);
        CHECK_EQ(m.coprocessor.size(), size_t(1));
        CHECK(m.coprocessor[0].code == 0x42000010 && m.coprocessor[0].next == kHostReturn);          // rfe in the slot of `jr ra`
        m.cop0_registers[13] = 0x24;
        CHECK_EQ(m.call("late_mfc0"), 9u);
        CHECK_EQ(lo32(m.ctx.r[3]), 0x24u);
    });
}

// Without the engine the registers are plain words and the command goes to the host, as in recomp.h; with it, everything goes through its functions.
static unsigned g_commands = 0;
TEST_CASE(geometry_engine) {
    every([](Machine& m) {
        const uint32_t data = m.address_of_data(m.kData);
        m.write<uint32_t>(data, 0xCAFE);
        CHECK_EQ(m.call("geometry", 0x11110000u, 0x2222u, data), 5u);
        CHECK_EQ(m.ctx.cop2_data[1], 0x11110000u);
        CHECK_EQ(m.ctx.cop2_control[31], 0x2222u);
        CHECK_EQ(m.read<uint32_t>(data + 4), 0x11110000u);
        CHECK_EQ(m.read<uint32_t>(data + 8), 0xCAFEu);
        CHECK_EQ(lo32(m.ctx.r[3]), 0x2222u);
        CHECK(m.cop2_commands.size() == 1 && m.cop2_commands[0] == 0x0180001);
    });
    static const interp::GeometryEngine engine = {
        [](const uint32_t* data, unsigned reg) { return data[reg] + 1; },
        [](uint32_t* data, unsigned reg, uint32_t value) { data[reg] = value + 0x10; },
        [](const uint32_t* control, unsigned reg) { return control[reg] + 0x100; },
        [](uint32_t* control, unsigned reg, uint32_t value) { control[reg] = value + 0x1000; },
        [](uint32_t* data, uint32_t*, uint32_t word) { ++g_commands; data[2] = word; },
    };
    InterpreterOptions options;
    options.geometry = &engine;
    Mixed x(kGuest, r3k_module, Way::interpreted, options);
    Machine& m = x.m;
    const uint32_t data = m.address_of_data(m.kData);
    m.write<uint32_t>(data, 0xCAFE);
    g_commands = 0;
    CHECK_EQ(m.call("geometry", 0x11110000u, 0x2222u, data), 5u);
    CHECK_EQ(m.ctx.cop2_data[1], 0x11110010u);                            // mtc2
    CHECK_EQ(m.ctx.cop2_control[31], 0x3222u);                            // ctc2
    CHECK_EQ(m.read<uint32_t>(data + 4), 0x11110011u);                    // swc2
    CHECK_EQ(m.read<uint32_t>(data + 8), 0x0180002u);                     // mfc2, of what the command left
    CHECK_EQ(lo32(m.ctx.r[3]), 0x3322u);                                  // cfc2
    CHECK_EQ(g_commands, 1u);
    CHECK(m.cop2_commands.empty());
}

// The numbers of test_pipeline_r3000: interpreted code costs what its translation costs.
TEST_CASE(guest_time) {
    every([](Machine& m) {
        const auto cost = [&m](const char* name, uint32_t a, uint32_t b = 0) { const uint64_t before = m.clock.now(); m.call(name, a, b); return m.clock.now() - before; };
        CHECK_EQ(cost("turns", 1), uint64_t(5));
        CHECK_EQ(cost("turns", 1000), uint64_t(3002));
        CHECK_EQ(cost("uneven", 1), uint64_t(4));
        CHECK_EQ(cost("uneven", 0), uint64_t(10));
        CHECK_EQ(cost("divides", 100, 7), uint64_t(39));
        CHECK_EQ(m.checkpoints, 0u);

        const uint32_t flag = m.address_of_data(m.kData);                 // an event comes while the guest waits for memory to change
        m.write<uint32_t>(flag, 0);
        Event change([&](uint64_t) { m.write<uint32_t>(flag, 1234); });
        m.clock.after(change, 5000);
        const uint64_t due = change.when();
        CHECK_EQ(m.call("wait_flag", flag), 1234u);
        CHECK(m.clock.now() >= due && m.clock.now() < due + 20);
        CHECK_EQ(m.checkpoints, 1u);
    });
    InterpreterOptions options;
    options.checkpoints = false;
    Mixed x(kGuest, r3k_module, Way::interpreted, options);
    const uint64_t before = x.m.clock.now();
    x.m.call("turns", 1000);
    CHECK_EQ(x.m.clock.now(), before);
}

// A loop with nothing in it does not count its turns.
TEST_CASE(waiting) {
    every([](Machine& m) {
        bool rang = false;
        Event bell([&](uint64_t) { rang = true; });
        m.clock.after(bell, 1000000000);
        m.at_checkpoint = [&](R3000Context& ctx) { if (rang) ctx.pc = kHostReturn; };
        const uint64_t due = bell.when();
        m.call("idle");
        CHECK(rang);
        CHECK(m.checkpoints <= 4);
        CHECK(m.clock.now() >= due && m.clock.now() < due + 100);
    });
    // The other ways to write it, and loops that look like one and are none: with an instruction in them, or an end
    const auto turns = [](void (*write)(Assembler&), uint64_t due_in) {
        Mixed x(kGuest, r3k_module, Way::interpreted);
        Assembler a(kFree);
        write(a);
        x.put(a);
        bool rang = false;
        Event bell([&](uint64_t) { rang = true; });
        x.m.clock.after(bell, due_in);
        x.m.at_checkpoint = [&](R3000Context& ctx) { if (rang) ctx.pc = kHostReturn; };
        set32(x.m.ctx.r[2], 0);
        x.m.call_at(kFree);
        CHECK(rang);
        CHECK(x.m.clock.now() >= bell.when() && x.m.clock.now() < bell.when() + 100);
        return lo32(x.m.ctx.r[2]);
    };
    const uint64_t far = 1000000000000;                                   // turn by turn this takes hours
    turns([](Assembler& a) { a.j(kFree); a.nop(); }, far);
    turns([](Assembler& a) { a.nop(); a.nop(); a.j(kFree); a.nop(); }, far);
    turns([](Assembler& a) { a.beq(t0, t0, a.bound()); a.nop(); }, far);
    turns([](Assembler& a) { a.blez(zero, a.bound()); a.nop(); }, far);
    turns([](Assembler& a) { a.bgez(zero, a.bound()); a.nop(); }, far);
    CHECK_EQ(turns([](Assembler& a) { a.j(kFree); a.addiu(v0, v0, 1); }, 1000), 501u);                    // 2 cycles a turn, and the time is up when more than 1000 are spent
    CHECK_EQ(turns([](Assembler& a) { auto l = a.bound(); a.addiu(v0, v0, 1); a.b(l); a.nop(); }, 900), 301u);
}

TEST_CASE(devices_and_views) {
    every([](Machine& m) {
        m.device_value = 0x12345678;
        CHECK_EQ(m.call("poke", 0xABCD1234u), 0x12345678u);
        CHECK_EQ(m.devices.size(), size_t(2));
        CHECK(m.devices[0].write && m.devices[0].address == 0x1F801074 && m.devices[0].value == 0x1234 && m.devices[0].bytes == 2);
        CHECK(!m.devices[1].write && m.devices[1].address == 0x1F801070 && m.devices[1].bytes == 4);
        m.device_value = 0x8001;
        CHECK_EQ(m.call("peek_halfword", 0xBF801070u), 0xFFFF8001u);
        const uint32_t data = m.address_of_data(m.kData);
        m.write<uint8_t>(data, 0x90);
        m.write<uint8_t>(data + 1, 0x90);
        CHECK_EQ(m.call("bytes", data ^ 0x20000000), 0xFFFFFF90u);
        CHECK_EQ(lo32(m.ctx.r[3]), 0x90u);
        CHECK_EQ(m.call_at(m["add3"] | 0x20000000, 1, 2), 6u);            // code by its uncached address
        CHECK_EQ(m.call("through_the_other_view"), 2u);
        CHECK_EQ(m.calls_to_nowhere, 0u);
    });
}

static int32_t host_add(R3000Context& ctx, int32_t a, int32_t b) { return a + b + int32_t(lo32(ctx.r[16])); }
TEST_CASE(functions_of_the_host) {
    Machine::resolve = [](const ImportStub& i) -> Function<R3000Context>* { return i.id == 7 ? &guest_function<MirroredEnv, &host_add> : nullptr; };
    for (const Way way : {Way::run, Way::fallback}) {
        auto x = make(way);
        x->forget(0);
        x->forget(1);
        x->m.table.add_imports(r3k_module);                               // interpreted code finds them as it finds everything: by the address of the stub
        set32(x->m.ctx.r[16], 100);
        CHECK_EQ(x->m.call<int32_t>("with_host", 1, 2), 104);
        CHECK_EQ(x->m.call<int32_t>("to_host", 1, 2), 103);
        CHECK_EQ(x->m.call<int32_t>("apply", 0x80000100u, 1, 2), 103);
        CHECK_EQ(x->m.calls_to_nowhere, 0u);
    }
    Machine::resolve = nullptr;
}

// Overlays, with the places named where code may be. Code that changed is interpreted as it is now: nothing is remembered of what was there.
TEST_CASE(where_code_may_be) {
    InterpreterOptions options;
    options.code = {{0x10000, 0x20000}, {0x40000, 0x41000}};
    Mixed x(kGuest, r3k_module, Way::interpreted, options);
    Machine& m = x.m;
    x.forget(0);
    x.forget(1);
    m.load(m.section("ovl_a"), 0x80040000);
    CHECK_EQ(m.call("in_overlay", 1), 101u);
    m.load(m.section("ovl_b"), 0x80040000);
    CHECK_EQ(m.call("in_overlay", 1), 2002u);
    CHECK_EQ(m.calls_to_nowhere, 0u);
    m.call_at(kFree);                                                     // memory, but no place for code
    CHECK_EQ(m.calls_to_nowhere, 1u);
    m.call_at(0x80010002);                                                // nor is this an address for an instruction
    CHECK_EQ(m.calls_to_nowhere, 2u);
}

TEST_CASE(no_instruction) {
    Mixed x(kGuest, r3k_module, Way::interpreted);
    Assembler a(kFree);
    a.addiu(v0, zero, 4);
    a.word(0xFC000001);
    a.jr(ra);
    a.addiu(v0, v0, 1);
    x.put(a);
    CHECK_EQ(x.m.call_at(kFree), 5u);                                     // the host of the test goes on; a console's stops here
    CHECK_EQ(x.m.untranslated.size(), size_t(1));
    CHECK_STR(x.m.untranslated[0].c_str(), "the word FC000001, no instruction of the r3000a,");
}

// Code that arrives while the program runs (a loader, a patch) among translated functions: into the middle of one, and out of one that it was called by, without coming back to it.
TEST_CASE(code_that_nobody_saw) {
    for (const Way way : {Way::run, Way::fallback}) {
        auto x = make(way);
        Machine& m = x->m;
        Assembler a(kFree);
        a.move(t3, ra);                                                   // home_by_another_way comes back through t3; its call is behind it, at 12 bytes from its start
        a.j(m["home_by_another_way"] + 12);
        a.addiu(v0, zero, 5);

        const uint32_t outer = a.here(), buffer = m.address_of_data(m.kData);
        auto target = a.label(), inner = a.label();
        a.li(t0, buffer);
        a.sw(ra, 0, t0);
        a.sw(sp, 4, t0);
        a.la(a0, inner);
        a.jal(m["apply"]);                                                // translated: it calls `inner` through the pointer
        a.nop();
        a.addiu(v0, zero, 1);                                             // nobody comes back here
        a.bind(target);
        a.lw(ra, 0, t0);
        a.addiu(v0, v0, 40);
        a.jr(ra);
        a.nop();
        a.bind(inner);
        a.li(t0, buffer);
        a.lw(sp, 4, t0);
        a.addiu(v0, zero, 2);
        a.j(target);
        a.nop();
        x->put(a);

        CHECK_EQ(m.call_at(kFree), 5u);
        CHECK_EQ(m.call_at(outer), 42u);
        CHECK_EQ(m.calls_to_nowhere, 0u);
        CHECK(m.untranslated.empty());
    }
}

TEST_MAIN_BEGIN
RUN(basics);
RUN(delay_slots);
RUN(load_delays);
RUN(numbers);
RUN(long_jump);
RUN(calls_to_the_host);
RUN(coprocessor_0);
RUN(geometry_engine);
RUN(guest_time);
RUN(waiting);
RUN(devices_and_views);
RUN(functions_of_the_host);
RUN(where_code_may_be);
RUN(no_instruction);
RUN(code_that_nobody_saw);
TEST_MAIN_END
