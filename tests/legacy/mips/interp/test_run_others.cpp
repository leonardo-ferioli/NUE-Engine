// The programs of the other pipeline tests, interpreted: with every function interpreted, and with half of them translated (every_way in mixed_machine.hpp). What they must give is the same, and comes from the same
// places (mips/pipeline_checks.hpp: the consoles' answers recorded by ps2autotests, and the source of each function).
#include "mips/pipeline_checks.hpp"
#include "mixed_machine.hpp"

using namespace nue::legacy::mips;
using namespace nue::legacy::mips::test;

extern const CodeModule<R3000Context> module;
extern const CodeModule<Vr4300Context> n64_module;
extern const CodeModule<R5900Context> ee_module, bad_module;
extern const CodeModule<AllegrexContext> psp_module;

namespace {
struct IopEnv { using Context = R3000Context; using Memory = FlatMemory; static constexpr Abi abi = Abi::o32; };
struct N64Env { using Context = Vr4300Context; using Memory = FlatBigEndianMemory; static constexpr Abi abi = Abi::o32; };
struct EeEnv { using Context = R5900Context; using Memory = FlatMemory; static constexpr Abi abi = Abi::eabi64; };
struct PspEnv { using Context = AllegrexContext; using Memory = FlatMemory; static constexpr Abi abi = Abi::eabi32; };
constexpr const char* kIop = NUE_GUEST_DIR_pipeline_iop "/pipeline_iop.nmp";
constexpr const char* kN64 = NUE_GUEST_DIR_pipeline_vr4300 "/pipeline_vr4300.nmp";
constexpr const char* kEe = NUE_GUEST_DIR_pipeline_r5900 "/pipeline_r5900.nmp";
constexpr const char* kUnresolved = NUE_GUEST_DIR_pipeline_unresolved "/pipeline_unresolved.nmp";
constexpr const char* kPsp = NUE_GUEST_DIR_pipeline_allegrex "/pipeline_allegrex.nmp";

InterpreterOptions processor(Profile profile) {
    InterpreterOptions options;
    options.profile = profile;
    return options;
}
}  // namespace

TEST_CASE(io_processor) {
    every_way([](Way way) { return std::make_unique<MixedMachine<IopEnv>>(kIop, ::module, way, processor(Profile::iop)); }, [](PipelineMachine<IopEnv>& m) {
        check_basics(m);
        check_delay_slots(m);
        check_recorded_delay_slots(m, false);
        check_load_delays(m);
        check_division(m);
        check_multiplication(m);
        check_unaligned(m);
        check_long_jump(m);
        check_calls_to_the_host(m);
    });
}

// Operands of 64 bits do not fit the calling convention's registers: they are put there by hand.
struct WideMachine {
    PipelineMachine<N64Env>& m;
    std::vector<PipelineMachine<N64Env>::Event>& traps = m.traps;
    uint32_t operator[](const char* name) const { return m[name]; }
    uint32_t call(const char* name, uint64_t a, uint64_t b) {
        set64(m.ctx.r[4], a);
        set64(m.ctx.r[5], b);
        return call_guest<N64Env, uint32_t>(m.ctx, m.base(), m[name]);
    }
};
TEST_CASE(nintendo_64) {
    every_way([](Way way) { return std::make_unique<MixedMachine<N64Env>>(kN64, n64_module, way); }, [](PipelineMachine<N64Env>& m) {
        check_basics(m);
        check_delay_slots(m);
        check_unaligned(m);
        check_calls_to_the_host(m);
        check_linked(m);
        WideMachine wide{m};
        check_traps<uint64_t, int64_t>(wide);
        CHECK_EQ(m.call("call_if_positive", 1), 42u);
        CHECK_EQ(m.call("call_if_positive", -1), m["call_if_positive"] + 20);
        CHECK_EQ(m.call("call_if_positive_likely", 0), 42u);
        CHECK_EQ(lo32(m.ctx.r[3]), 7u);
        CHECK_EQ(m.call("call_if_positive_likely", -1), m["call_if_positive_likely"] + 20);
        CHECK_EQ(lo32(m.ctx.r[3]), 0u);
    });
}

TEST_CASE(emotion_engine) {
    every_way([](Way way) { return std::make_unique<MixedMachine<EeEnv>>(kEe, ee_module, way); }, [](PipelineMachine<EeEnv>& m) {
        check_basics(m);
        check_delay_slots(m);
        check_recorded_delay_slots(m, true);
        check_unaligned(m);
        check_long_jump(m);
        check_calls_to_the_host(m);
        check_division(m);
        check_traps<uint64_t, int64_t>(m);
        CHECK_EQ(m.call<uint64_t>("total", uint64_t(300)), uint64_t(45150));
        Event done([&](uint64_t) { m.cop0_registers[32] = 1; });         // bc0f: the line comes up at an event, while the guest does nothing but ask
        m.clock.after(done, 1000);
        CHECK_EQ(m.call("wait_condition"), 3u);
        CHECK(m.clock.now() >= done.when() && m.clock.now() < done.when() + 20);
    });
}

TEST_CASE(playstation_portable) {
    const auto make = [](uint32_t code, uint32_t data) {
        return [code, data](Way way) {
            auto x = std::make_unique<MixedMachine<PspEnv>>(kPsp, psp_module, way);
            x->m.load(x->m.section(".text"), code);
            x->m.load(x->m.section(".data"), data);
            x->m.relocate();
            return x;
        };
    };
    const auto checks = [](PipelineMachine<PspEnv>& m) {
        check_basics(m);
        check_delay_slots(m);
        check_unaligned(m);
        check_signed_division(m);
        check_multiplication(m);
        check_calls_to_the_host(m);
        check_linked(m);
        check_traps<uint32_t, int32_t>(m);
        CHECK_EQ(m.call("data_word"), 0x12345678u);
        CHECK_EQ(m.call("through_pointer"), 42u);
        CHECK_EQ(m.calls_to_nowhere, 0u);

        m.checkpoints = 0;
        unsigned bells = 0;
        Event bell([&](uint64_t when) { ++bells; m.clock.at(bell, when + 1000); });
        m.clock.after(bell, 1000);
        const uint64_t before = m.clock.now();
        set32(m.ctx.r[2], 0);
        CHECK_EQ(m.call("spin", 10000), 9999u);
        CHECK_EQ(m.clock.now() - before, uint64_t(30002));               // the time of its translation (test_pipeline_allegrex)
        CHECK(bells >= 29 && bells <= 30);
        CHECK_EQ(m.checkpoints, bells);
        m.clock.cancel(bell);
    };
    every_way(make(0x10000, 0x30000), checks);
    every_way(make(0x50000, 0x71800), checks);                           // somewhere else than where it was linked
}

// What the recompiler cannot translate. ps2autotests, tests/cpu/ee/branchdelay.expected (ISC, copyright (c) 2014 ps2autotests project contributors): "beq: delay branch: 00000002". Of four branches in each other's
// slots the second one's target is reached, after one instruction at the first one's.
TEST_CASE(without_a_translation) {
    MixedMachine<EeEnv> x(kUnresolved, bad_module, Way::interpreted);
    CHECK_EQ(x.m.call("stacked_branches"), 2u);
    CHECK(x.m.untranslated.empty());
    CHECK_EQ(x.m.call("reaches_nonsense"), 5u);                          // the host of the test goes on behind the word that is no instruction, and there the function goes on too
    CHECK_EQ(x.m.untranslated.size(), size_t(1));
    CHECK_STR(x.m.untranslated[0].c_str(), "the word EC000000, no instruction of the r5900,");
}

TEST_MAIN_BEGIN
RUN(io_processor);
RUN(nintendo_64);
RUN(emotion_engine);
RUN(playstation_portable);
RUN(without_a_translation);
TEST_MAIN_END
