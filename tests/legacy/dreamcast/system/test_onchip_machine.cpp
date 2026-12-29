// The chip in the console's machine, put together as a program for the console does it, and code in the form that the recompiler writes: timers and transfers that interrupt it, loops that wait for a flag, `trapa`,
// sleep, and the two registers that change what memory is.
#include "dreamcast/bridge/bridge_code.hpp"

#include "onchip_support.hpp"

using namespace nue::legacy::dreamcast;
using namespace nue::legacy::dreamcast::test;

// The handler of all interrupts: writes down which one it was, clears the flag of its device as a driver does, and returns.        20 cycles
SH_FUNC(chip_handler) {
    SH_ENTER(0x8C00FA00)
    ctx.r[0] = SH_LOAD_U32(0xFF000028u);
    ctx.r[1] = SH_LOAD_U32(kHandled);
    SH_STORE_U32(kTrace + 4u * ctx.r[1], ctx.r[0]);
    SH_STORE_U32(kHandled, ctx.r[1] + 1u);
    if (ctx.r[0] == 0x400u) SH_STORE_U16(0xFFD80010u, SH_LOAD_U16(0xFFD80010u) & ~0x100u);
    if (ctx.r[0] == 0x660u) SH_STORE_U32(0xFFA0001Cu, 0u);
    ctx.cycles += 20u;
    { const uint32_t target = SH_LEAVE_EXCEPTION(); SH_RETURN(target) }
    SH_RESUME_BEGIN SH_RESUME_END
}

// while (!(TCR0 & 0x100));                                        nine cycles a turn, and three to return
SH_FUNC(sub_8C013000) {
    SH_ENTER(0x8C013000)
loc_8C013002:
    ctx.r[1] = SH_LOAD_U16(0xFFD80010u);
    if ((ctx.r[1] & 0x100u) == 0u) { SH_CHECKPOINT(0x8C013002, 9) goto loc_8C013002; }
    { const uint32_t target = ctx.pr; ctx.cycles += 3u; SH_RETURN(target) }
    SH_RESUME_BEGIN SH_RESUME_CASE(8C013002) SH_RESUME_END
}

// trapa #42; return r8
SH_FUNC(sub_8C013100) {
    SH_ENTER(0x8C013100)
    ctx.cycles += 3u;
    SH_TRAPA(0x8C013102, 42u, 0x8C013104)
loc_8C013104:
    ctx.r[0] = ctx.r[8];
    { const uint32_t target = ctx.pr; ctx.cycles += 3u; SH_RETURN(target) }
    SH_RESUME_BEGIN SH_RESUME_CASE(8C013104) SH_RESUME_END
}
// Its handler: r8 = EXPEVT << 16 | TRA
SH_FUNC(trap_handler) {
    SH_ENTER(0x8C00F500)
    ctx.r[8] = SH_LOAD_U32(0xFF000024u) << 16 | SH_LOAD_U32(0xFF000020u);
    ctx.cycles += 10u;
    { const uint32_t target = SH_LEAVE_EXCEPTION(); SH_RETURN(target) }
    SH_RESUME_BEGIN SH_RESUME_END
}

// Three turns; *(kSeen) = handled; IPRA = 0xF000; three turns; *(kSeen + 4) = handled
SH_FUNC(sub_8C013200) {
    SH_ENTER(0x8C013200)
    ctx.r[8] = 3u;
loc_8C013202:
    ctx.r[8] -= 1u;
    if (ctx.r[8] != 0u) { SH_CHECKPOINT(0x8C013202, 10) goto loc_8C013202; }
    SH_STORE_U32(kSeen, SH_LOAD_U32(kHandled));
    SH_STORE_U16(0xFFD00004u, 0xF000u);
    ctx.r[8] = 3u;
loc_8C013210:
    ctx.r[8] -= 1u;
    if (ctx.r[8] != 0u) { SH_CHECKPOINT(0x8C013210, 10) goto loc_8C013210; }
    SH_STORE_U32(kSeen + 4u, SH_LOAD_U32(kHandled));
    { const uint32_t target = ctx.pr; ctx.cycles += 3u; SH_RETURN(target) }
    SH_RESUME_BEGIN SH_RESUME_CASE(8C013202) SH_RESUME_CASE(8C013210) SH_RESUME_END
}

namespace {

const CodeEntry kChipEntries[] = {{0, 0x10, chip_handler}};
const CodeSection kChipHandler = {"chip", kInterruptVector, 0x10, nullptr, 0, 0, 0, kChipEntries, 1, true};

struct Whole {
    Whole() : chip(*console.unit), interrupts(holly, chip) {
        Machine& machine = *console.unit;
        machine.onchip().add(0xFF000000, 0x01000000, chip, "SH7091");
        chip.on_cache_control([&machine](uint32_t ccr) { machine.cache_control(ccr); });
        chip.on_queue_target([&machine](unsigned queue, uint32_t qacr) { machine.set_queue_target(queue, qacr); });
        machine.set_interrupts(&interrupts);
    }
    Machine* operator->() { return console.unit.get(); }
    // As the program does it, through the machine.
    uint32_t get(uint32_t address, unsigned bytes) { return uint32_t(console.read(address, bytes)); }
    void set(uint32_t address, uint32_t value, unsigned bytes) { console.write(address, value, bytes); }
    uint32_t word(uint32_t address) { return console.word(address); }

    Console console;
    OtherPart holly;
    system::OnChip chip;
    system::Interrupts interrupts;
};

}  // namespace

TEST_CASE(a_timer_that_interrupts) {
    // Every 100 counts of 16 cycles, in a program whose turns are 10 cycles long.
    Whole c;
    c.console.add(kTurnsProgram);
    c.console.add(kChipHandler);
    c.set(IPRA, 0x9000, 2);
    c.set(TCOR, 99, 4);
    c.set(TCNT, 99, 4);
    c.set(TCR, 0x20, 2);
    c.set(TSTR, 1, 1);
    c.console.open(8);
    CHECK(c->run_until(1600 * 25 + 100));
    CHECK_EQ(c->now(), uint64_t(1600 * 25 + 100));
    CHECK_EQ(c.word(kHandled), 25u);
    CHECK_EQ(c.word(kTurns), (1600u * 25 + 100 - 25 * 20) / 10);
    for (uint32_t i = 0; i < 25; ++i) CHECK_EQ(c.word(kTrace + 4 * i), 0x400u);
    // Kept out by the mask, and let in by a higher level.
    c.console.open(9);
    CHECK(c->run_until(45000));
    CHECK_EQ(c.word(kHandled), 25u);
    CHECK_EQ(c.get(TCR, 2), 0x120u);
    c.set(IPRA, 0xA000, 2);
    CHECK(c->run_until(45100));
    CHECK_EQ(c.word(kHandled), 26u);
}

TEST_CASE(a_loop_that_waits_for_a_timer) {
    Whole c;
    c->functions().set(0x8C013000, sub_8C013000);
    c.set(TCNT, 99, 4);
    c.set(TSTR, 1, 1);
    c->call<Env>(0x8C013000);
    CHECK_EQ(c->now(), uint64_t((1600 + 8) / 9 * 9 + 3));          // the first look after the 100th count
}

TEST_CASE(a_level_that_the_program_opens) {
    Whole c;
    c.console.add(kChipHandler);
    c->functions().set(0x8C013200, sub_8C013200);
    c.console.open();
    c.set(TCNT, 0, 4);
    c.set(TCR, 0x20, 2);
    c.set(TSTR, 1, 1);
    c->clock().spend(16);                                          // it is through, and at level 0 nobody hears of it
    c->call<Env>(0x8C013200);
    CHECK_EQ(c.word(kSeen), 0u);
    CHECK_EQ(c.word(kSeen + 4), 1u);
    CHECK_EQ(c.word(kTrace), 0x400u);
}

TEST_CASE(asleep_until_a_copy_is_there) {
    Whole c;
    c.console.add(kSleepProgram);
    c.console.add(kChipHandler);
    c->start(0x8C010100);
    c.console.open(4);
    for (uint32_t i = 0; i < 2048; ++i) c.console.word(0x8C100000 + 4 * i, i * 0x9E3779B1u);
    c.set(IPRC, 0x0A00, 2);
    c.set(SAR + 0x10, 0x8C100000, 4);
    c.set(DAR + 0x10, 0xAC300000, 4);
    c.set(DMATCR + 0x10, 256, 4);
    c.set(CHCR + 0x10, 0x5445, 4);
    const uint64_t time = 256 * 44;                                // 32 bytes: twice an access of 16 cycles and three beats of 2
    CHECK(c->run_until(time - 1));
    CHECK_EQ(c.word(kTurns), 0u);
    CHECK(c->run_until(time + 100));
    CHECK_EQ(c.word(kTurns), 1u);
    CHECK_EQ(c.word(kHandled), 1u);
    CHECK_EQ(c.word(kTrace), 0x660u);
    unsigned wrong = 0;
    for (uint32_t i = 0; i < 2048; ++i) wrong += c.word(0x8C300000 + 4 * i) != i * 0x9E3779B1u;
    CHECK_EQ(wrong, 0u);
    CHECK_EQ(c.word(0x8C302000), 0u);
}

TEST_CASE(a_trap) {
    Whole c;
    c->functions().set(0x8C013100, sub_8C013100);
    c->functions().set(kGeneralVector, trap_handler);
    c.console.open(3);
    CHECK_EQ((c->call<Env, uint32_t>(0x8C013100)), 0x160u << 16 | 42u << 2);
}

TEST_CASE(what_changes_memory) {
    Whole c;
    // Half of the cache for data as memory.
    c.set(0x7C000010, 0x12345678, 4);
    CHECK_EQ(c.get(0x7C000010, 4), 0u);
    c.set(CCR, 0x21, 4);
    c.set(0x7C000010, 0x12345678, 4);
    CHECK_EQ(c.get(0x7C000010, 4), 0x12345678u);
    c.set(CCR, 0x01, 4);
    CHECK_EQ(c.get(0x7C000010, 4), 0u);
    // The store queues, sent to main memory instead of the tile accelerator.
    c.set(QACR0, 0x0C, 4);
    for (uint32_t n = 0; n < 8; ++n) c.set(0xE0000000 + 4 * n, 0xAB00 + n, 4);
    static_cast<nue::legacy::sh::Host&>(*c.console.unit).prefetch(c.console.ctx(), c->base(), 0xE0400000);
    CHECK_EQ(c.word(0x8C400000), 0xAB00u);
    CHECK_EQ(c.word(0x8C40001C), 0xAB07u);
}

// The bytes in memory are only looked at, so any will do.
SH_FUNC(arrived) { SH_ENTER(0x8C180000) ctx.r[0] = 77u; { const uint32_t target = ctx.pr; ctx.cycles += 3u; SH_RETURN(target) } SH_RESUME_BEGIN SH_RESUME_END }

TEST_CASE(new_code) {
    // Copied by a channel: its end says that code may be there. Written by the program: the emptied cache says so.
    uint8_t bytes[256];
    for (uint32_t i = 0; i < sizeof bytes; ++i) bytes[i] = uint8_t(i * 3 + 1);
    const CodeEntry entries[] = {{0, 0x10, arrived}};
    const CodeRange code[] = {{0, sizeof bytes}};
    const CodeSection sections[] = {{"arrived", 0x8C180000, sizeof bytes, code, 1, code_hash(bytes, sizeof bytes, code, 1), code_hash(bytes, sizeof bytes, code, 1, kHeadBytes), entries, 1, false}};
    const CodeModule arrives = {kCodeModuleVersion, Profile::sh4, "arrives", 0, sections, 1};
    for (const bool copied : {true, false}) {
        Whole c;
        c->add_code(arrives);
        CHECK(c->functions().find(0x8C180000) == nullptr);
        std::memcpy(c.console.at(copied ? 0x8C200000 : 0x8C180000), bytes, sizeof bytes);
        if (copied) {
            c.set(SAR, 0x8C200000, 4);
            c.set(DAR, 0x8C180000, 4);
            c.set(DMATCR, sizeof bytes / 32, 4);
            c.set(CHCR, 0x5441, 4);
            c->clock().spend(sizeof bytes / 32 * 44);
            CHECK_EQ(c.get(CHCR, 4) & 2, 2u);
        } else c.set(CCR, 0x0909, 4);
        CHECK(c->functions().find(0x8C180000) == arrived);
        CHECK_EQ((c->call<Env, uint32_t>(0x8C180000)), 77u);
    }
}

int main() {
    std::string why;
    if (!Machine::create(&why)) {
        std::printf("skipped: %s\n", why.c_str());
        return 77;
    }
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::set_terminate(nue_test::on_terminate);
    RUN(a_timer_that_interrupts);
    RUN(a_loop_that_waits_for_a_timer);
    RUN(a_level_that_the_program_opens);
    RUN(asleep_until_a_copy_is_there);
    RUN(a_trap);
    RUN(what_changes_memory);
    RUN(new_code);
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
