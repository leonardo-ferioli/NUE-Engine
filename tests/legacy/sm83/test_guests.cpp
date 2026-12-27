// Translated programs in the run loop: the guests of guests.hpp, written as cartridges by make_guests.cpp, translated by nue_sm83_recomp and compiled. They end with the registers, memory and time that the model
// gives, do the same on the bus in the same machine cycles, and what is still interpreted is known one by one. Then the same cut anywhere, at double speed, with functions of the port in the place of the program's, and
// one bank that is seen in both windows.
#include "asm/assembler.hpp"
#include "emit_guests.hpp"
#include "emit_support.hpp"
#include "guests.hpp"
#include "nue_test.h"

#include "sm83_bcd.h"
#include "sm83_ei_di.h"
#include "sm83_ei_halt.h"
#include "sm83_far_call.h"
#include "sm83_halt.h"
#include "sm83_halt_bug.h"
#include "sm83_halt_no_ime.h"
#include "sm83_hooked.h"
#include "sm83_inline_arguments.h"
#include "sm83_multiply.h"
#include "sm83_oam_dma_routine.h"
#include "sm83_overlap.h"
#include "sm83_own_bank_switch.h"
#include "sm83_patched_operand.h"
#include "sm83_priority.h"
#include "sm83_push_ret.h"
#include "sm83_request_by_hand.h"
#include "sm83_stack_as_data.h"
#include "sm83_straddle.h"
#include "sm83_table.h"
#include "sm83_views.h"

using namespace nue::legacy::sm83;
using namespace nue::legacy::sm83::test;

struct Translated {
    const char* name;
    const Program* program;
    const char* rom;                                               // the file it was made from
    unsigned interpreted;                                          // instructions that have no translation
};
#define TRANSLATED(name, interpreted) {#name, &sm83_##name##_program, NUE_GUEST_DIR_sm83_##name "/sm83_" #name ".gb", interpreted}
static const Translated kTranslated[] = {
    TRANSLATED(multiply, 0),
    TRANSLATED(bcd, 0),
    TRANSLATED(far_call, 0),
    TRANSLATED(table, 0),
    TRANSLATED(inline_arguments, 0),
    TRANSLATED(push_ret, 0),
    TRANSLATED(patched_operand, 8),                                // two calls of four instructions in memory
    TRANSLATED(oam_dma_routine, 84),                               // the routine in high memory
    TRANSLATED(own_bank_switch, 0),
    TRANSLATED(overlap, 0),
    TRANSLATED(straddle, 1),                                       // the instruction at 3FFE has its last byte in whatever bank is at 4000
    TRANSLATED(stack_as_data, 0),
    TRANSLATED(ei_di, 0),
    TRANSLATED(halt, 0),
    TRANSLATED(halt_no_ime, 0),
    TRANSLATED(halt_bug, 2),                                       // the instruction after each HALT, whose first byte is read twice
    TRANSLATED(priority, 0),
    TRANSLATED(request_by_hand, 0),
    TRANSLATED(ei_halt, 0),
};
static_assert(sizeof kTranslated / sizeof kTranslated[0] == sizeof kGuests / sizeof kGuests[0]);

// Code in memory is interpreted as long as the program has no block of it. With blocks for all of it nothing is left.
static unsigned interpreted(const Translated& t) { return t.program->ram_block_count ? 0 : t.interpreted; }

static bool same(const Context& c, const Context& expected, const char* what, const char* name) {
    const char* const field = difference(c, expected);
    if (field) std::printf("  %s, %s: %s differs (pc %04X, %04X; now %llu, %llu)\n", name, what, field, c.pc, expected.pc, static_cast<unsigned long long>(c.now), static_cast<unsigned long long>(expected.now));
    return !field;
}

TEST_CASE(guests) {
    for (size_t n = 0; n < sizeof kGuests / sizeof kGuests[0]; ++n) {
        const Guest& g = kGuests[n];
        const Translated& t = kTranslated[n];
        CHECK_STR(t.name, g.name);
        const std::vector<uint8_t> rom = read_bytes(t.rom);
        CHECK(rom_hash(rom.data(), rom.size()) == g.rom);          // what the model ran
        char message[200] = "";
        CHECK(check_program(*t.program, rom.data(), rom.size(), message, sizeof message));
        if (rom.size() != 0x10000) continue;

        const uint64_t until = uint64_t(g.cycles) * 8;
        Recorder plain(rom), fast(rom);
        Cartridge direct(rom, true);                               // memory through the pages, as a console has it
        direct.watch();
        for (Cartridge* m : {static_cast<Cartridge*>(&plain), static_cast<Cartridge*>(&fast), &direct}) {
            prepare(*m, g);
            if (m != &plain) m->c.program = t.program;
            run(m->c, until);
        }
        CHECK(plain.bus_hash() == g.bus);                          // the reference of the accesses is the model's, access by access
        Context expected = plain.c;
        ops::set_af(expected, g.af);
        set_bc(expected, g.bc);
        set_de(expected, g.de);
        set_hl(expected, g.hl);
        expected.sp = g.end_sp;
        expected.pc = g.pc;
        expected.ime = g.ime;
        expected.rom_bank[1] = g.bank;
        expected.now = until;
        CHECK(same(plain.c, expected, "interpreted", g.name));
        CHECK(same(fast.c, expected, "translated", g.name));
        CHECK(same(direct.c, expected, "translated, with pages", g.name));
        CHECK(fast.memory() == plain.memory());
        CHECK(direct.memory() == plain.memory());
        const bool bus = fast.accesses == plain.accesses;
        CHECK(bus);
        if (!bus) { std::printf("  %s\n", g.name); print_difference(fast.accesses, plain.accesses); }
        CHECK_EQ(plain.interpreted, g.instructions);
        CHECK_EQ(fast.interpreted, interpreted(t));
        CHECK_EQ(direct.interpreted, interpreted(t));
        if (fast.interpreted != interpreted(t)) std::printf("  %s\n", g.name);
    }
}

// Where a run is cut changes nothing. One attempt ends after every machine cycle: then every instruction is entered from the loop.
TEST_CASE(cut_anywhere) {
    Random random{41};
    const uint64_t until = 600 * 8;
    for (size_t n = 0; n < sizeof kGuests / sizeof kGuests[0]; ++n) {
        const Guest& g = kGuests[n];
        const Translated& t = kTranslated[n];
        const std::vector<uint8_t> rom = make_rom(g.source, 4);
        Recorder plain(rom), whole(rom);
        prepare(plain, g);
        prepare(whole, g);
        whole.c.program = t.program;
        run(plain.c, until);
        run(whole.c, until);
        for (unsigned attempt = 0; attempt < 50; ++attempt) {
            Recorder m(rom);
            prepare(m, g);
            m.c.program = t.program;
            for (uint64_t at = 0; at < until;) { at += attempt ? 1 + random(40 * 8) : 8; run(m.c, at < until ? at : until); }
            const bool good = same(m.c, plain.c, "cut", g.name) && m.memory() == plain.memory() && m.accesses == plain.accesses && m.interpreted == whole.interpreted;
            if (!good) std::printf("  guest %s, attempt %u\n", g.name, attempt);
            CHECK(good);
            if (!good) break;
        }
    }
}

TEST_CASE(double_speed) {
    for (size_t n = 0; n < sizeof kGuests / sizeof kGuests[0]; ++n) {
        const std::vector<uint8_t> rom = make_rom(kGuests[n].source, 4);
        Recorder plain(rom), fast(rom);
        for (Recorder* m : {&plain, &fast}) {
            prepare(*m, kGuests[n]);
            m->c.mcycle = 4;
        }
        fast.c.program = kTranslated[n].program;
        run(plain.c, 600 * 8);
        run(fast.c, 600 * 8);
        CHECK(same(fast.c, plain.c, "double speed", kGuests[n].name));
        CHECK(fast.accesses == plain.accesses);
        CHECK(fast.memory() == plain.memory());
    }
}

// ---- functions of the port. The one at the head of the loop is also reached from inside of the function that it interrupts
static unsigned at_mul, at_next;
static bool by_the_host;
void sm83_test_hook_mul(Context& c) {
    ++at_mul;
    CHECK_EQ(int(c.pc), int(kMul));
    if (!by_the_host) { sm83_hooked_names::mul(c); return; }       // what it replaces
    set_hl(c, unsigned(c.d) * c.e);
    c.pc = ops::pop(c);                                            // RET
}
void sm83_test_hook_next(Context& c) {
    ++at_next;
    CHECK_EQ(int(c.pc), int(kNext));
    sm83_hooked_sm83_b000_0161(c);
}

TEST_CASE(hooks) {
    const Guest& g = kGuests[0];                                   // multiply
    const std::vector<uint8_t> rom = read_bytes(NUE_GUEST_DIR_sm83_hooked "/sm83_hooked.gb");
    CHECK(rom_hash(rom.data(), rom.size()) == g.rom);
    CHECK(&sm83_hooked_names::mul == &sm83_hooked_sm83_b000_015B);
    CHECK(&sm83_hooked_names::mul_next_bit == &sm83_hooked_sm83_b000_0161);

    Recorder plain(rom);
    prepare(plain, g);
    run(plain.c, uint64_t(g.cycles) * 8);
    for (const unsigned step : {g.cycles * 8u, 8u}) {              // in one piece and in the smallest ones
        Recorder m(rom);
        prepare(m, g);
        m.c.program = &sm83_hooked_program;
        at_mul = at_next = 0;
        for (uint64_t at = step; at <= uint64_t(g.cycles) * 8; at += step) run(m.c, at);
        CHECK(same(m.c, plain.c, "hooked", g.name));
        CHECK(m.accesses == plain.accesses);
        CHECK_EQ(at_mul, 1u);
        CHECK_EQ(at_next, 4u);                                     // 0D has four bits
        CHECK_EQ(m.interpreted, 0u);
    }
    by_the_host = true;
    at_next = 0;
    Recorder m(rom);
    prepare(m, g);
    m.c.program = &sm83_hooked_program;
    run(m.c, uint64_t(g.cycles) * 8);
    CHECK_EQ(int(hl(m.c)), int(g.hl));
    CHECK_EQ(int(m.c.pc), int(g.pc));
    CHECK_EQ(int(m.c.sp), int(g.end_sp));
    CHECK_EQ(at_next, 0u);
    by_the_host = false;
}

// Bank 1 at 0000, as the first mapper has it in its second mode, and at 4000: other functions, and what is relative goes to other places.
TEST_CASE(one_bank_in_two_windows) {
    CHECK(&sm83_views_names::low == &sm83_views_sm83_w001_0150);
    CHECK(&sm83_views_names::high == &sm83_views_sm83_b001_4150);
    for (const bool high : {false, true}) {
        Cartridge m(read_bytes(NUE_GUEST_DIR_sm83_views "/sm83_views.gb"));
        Context& c = m.c;
        c.program = &sm83_views_program;
        const uint16_t base = high ? 0x4000 : 0;
        c.rom_bank[high ? 1 : 0] = 1;
        c.pc = uint16_t(base + 0x0150);
        c.deadline = 6 * 8;                                        // LD A,41; LD C,A; CP A,42; JR NZ over the next one, which takes the time past it
        Function* const f = lookup(c);
        CHECK(f == (high ? &sm83_views_sm83_b001_4150 : &sm83_views_sm83_w001_0150));
        if (!f) continue;
        f(c);
        CHECK_EQ(int(c.pc), base + 0x0159);
        CHECK_EQ(c.now, uint64_t(8 * 8));
        CHECK_EQ(int(c.a), 0x41);
        CHECK_EQ(int(c.c), 0x41);
        CHECK_EQ(int(c.f), int(kN | kH | kC));
        c.deadline = 0;
        f(c);                                                      // INC C: one instruction, since the time is over before the next
        CHECK_EQ(int(c.c), 0x42);
        CHECK_EQ(int(c.pc), base + 0x015A);
        c.rom_bank[high ? 1 : 0] = 2;                              // another bank, and nobody found code in it
        c.pc = uint16_t(base + 0x0150);
        CHECK(lookup(c) == nullptr);
    }
}

TEST_MAIN_BEGIN
RUN(guests);
RUN(cut_anywhere);
RUN(double_speed);
RUN(hooks);
RUN(one_bank_in_two_windows);
TEST_MAIN_END
