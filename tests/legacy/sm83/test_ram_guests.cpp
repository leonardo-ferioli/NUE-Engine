// Code in memory, translated: the programs of trace_guests.hpp in three ways that have to end the same, with the same accesses in the same machine cycles: interpreted, translated, and translated again with the trace
// that a run of the first translation wrote (make_ram_again.cpp). In the third nothing is interpreted any more, wherever it is cut, but the instruction that the program makes anew every time.
#include "asm/assembler.hpp"
#include "nue_test.h"
#include "trace_support.hpp"

#include "sm83_ram_border.h"
#include "sm83_ram_border_again.h"
#include "sm83_ram_generated.h"
#include "sm83_ram_generated_again.h"
#include "sm83_ram_over.h"
#include "sm83_ram_over_again.h"
#include "sm83_ram_patch.h"
#include "sm83_ram_patch_again.h"
#include "sm83_ram_places.h"
#include "sm83_ram_places_again.h"
#include "sm83_ram_transfer.h"
#include "sm83_ram_transfer_again.h"

using namespace nue::legacy::sm83;
using namespace nue::legacy::sm83::test;

struct Twice {
    const char* name;
    const Program *first, *again;
    const char* rom;
    unsigned in_memory;                                            // instructions in memory that the first translation leaves to the interpreter: all, but for the transfer routines (counted by the model)
    unsigned generated;                                            // of them, after the first four versions of an address
    unsigned left;                                                 // what the second one leaves
};
#define TWICE(name, in_memory, generated, left) {#name, &sm83_ram_##name##_program, &sm83_ram_##name##_again_program, NUE_GUEST_DIR_sm83_ram_##name##_again "/sm83_ram_" #name "_again.gb", in_memory, generated, left}
static const Twice kTwice[] = {
    TWICE(patch, 41, 0, 0),
    TWICE(over, 96, 0, 0),
    TWICE(transfer, 0, 0, 0),
    TWICE(border, 44, 0, 0),
    TWICE(generated, 54, 14, 18),                                  // two rounds of nine opcodes at C300
    TWICE(places, 10, 0, 0),
};
static_assert(sizeof kTwice / sizeof kTwice[0] == sizeof kMemoryGuests / sizeof kMemoryGuests[0]);
static constexpr size_t kCount = sizeof kTwice / sizeof kTwice[0];

static std::vector<uint8_t> rom_of(size_t n) {
    const std::vector<uint8_t> rom = read_bytes(kTwice[n].rom);
    CHECK_STR(kTwice[n].name, kMemoryGuests[n].name);
    CHECK(rom == make_rom(kMemoryGuests[n].source, 4));
    return rom;
}

TEST_CASE(run_trace_translate_again) {
    for (size_t n = 0; n < kCount; ++n) {
        const MemoryGuest& g = kMemoryGuests[n];
        const Twice& t = kTwice[n];
        const std::vector<uint8_t> rom = rom_of(n);
        if (rom.size() != 0x10000) continue;
        const uint64_t until = uint64_t(g.cycles) * 8;
        Console plain(rom), first(rom), again(rom);
        first.c.program = t.first;
        again.c.program = t.again;
        for (Console* m : {&plain, &first, &again}) run(m->c, until);

        Context expected = plain.c;
        ops::set_af(expected, g.af);
        set_bc(expected, g.bc);
        set_de(expected, g.de);
        set_hl(expected, g.hl);
        expected.sp = 0xDFFE;
        expected.now = until;
        CHECK(same_state(plain.c, expected, g.name, "interpreted"));
        CHECK_EQ(plain.interpreted, g.instructions);
        CHECK(same_state(first.c, plain.c, g.name, "translated"));
        CHECK(same_state(again.c, plain.c, g.name, "translated again"));
        for (const Console* m : {&first, &again}) {
            CHECK(m->memory() == plain.memory());
            const bool bus = m->accesses == plain.accesses;
            CHECK(bus);
            if (!bus) { std::printf("  %s\n", g.name); print_difference(m->accesses, plain.accesses); }
        }
        CHECK(first.interpreted >= t.in_memory);
        CHECK_EQ(again.interpreted, t.left);
        if (again.interpreted != t.left) std::printf("  %s\n", g.name);
    }
}

// What a trace of each says. That of the second one is empty: there is nothing left to do.
TEST_CASE(traces) {
    for (size_t n = 0; n < kCount; ++n) {
        const Twice& t = kTwice[n];
        const std::vector<uint8_t> rom = rom_of(n);
        if (rom.size() != 0x10000) continue;
        for (const Program* program : {t.first, t.again}) {
            Console m(rom);
            m.c.program = program;
            Trace trace;
            trace.watch(m.c);
            run(m.c, uint64_t(kMemoryGuests[n].cycles) * 8);
            const TraceCounters& c = trace.counters();
            CHECK_EQ(c.never, uint64_t(0));
            CHECK(c.interpreting < m.c.now && c.asleep == 0 && c.interrupts == 0);
            if (program == t.first) {
                CHECK_EQ(c.memory + c.generated, uint64_t(t.in_memory));
                CHECK_EQ(c.generated, uint64_t(t.generated));
                if (std::string(t.name) == "places") CHECK(c.rom > 0);             // the page that nobody can know
                continue;
            }
            CHECK(trace.places().empty());
            if (!t.left) { CHECK(trace.runs().empty() && trace.generated().empty()); CHECK_EQ(c.interpreting, uint64_t(0)); }
            else CHECK(trace.generated() == std::vector<uint16_t>{0xC300});
            if (!trace.places().empty() || (!t.left && !trace.runs().empty())) std::printf("  %s\n%s", t.name, trace.write().c_str());
        }
    }
}

// Every instruction of a block is an entrance, and the block has to be there again whenever the loop comes back to it: also right after a write that changed it, and in the middle of a wait.
TEST_CASE(cut_anywhere) {
    Random random{76};
    for (size_t n = 0; n < kCount; ++n) {
        const std::vector<uint8_t> rom = rom_of(n);
        if (rom.size() != 0x10000) continue;
        const uint64_t until = uint64_t(kMemoryGuests[n].cycles) * 8;
        Console plain(rom);
        run(plain.c, until);
        for (unsigned attempt = 0; attempt < 40; ++attempt) {
            Console m(rom);
            m.c.program = kTwice[n].again;
            m.c.mcycle = 8;
            for (uint64_t at = 0; at < until;) { at += attempt ? 1 + random(40 * 8) : 8; run(m.c, at < until ? at : until); }
            const bool good = same_state(m.c, plain.c, kTwice[n].name, "cut") && m.memory() == plain.memory() && m.accesses == plain.accesses && m.interpreted == kTwice[n].left;
            if (!good) std::printf("  %s, attempt %u: %u interpreted\n", kTwice[n].name, attempt, m.interpreted);
            CHECK(good);
            if (!good) break;
        }
    }
}

// The transfer routine at every address of high memory and at some of work memory, entered at each of its instructions.
TEST_CASE(transfer_routine_anywhere) {
    const std::vector<uint8_t> rom = rom_of(2);
    const uint8_t routine[] = {0x3E, 0xC1, 0xE0, 0x46, 0x3E, 0x28, 0x3D, 0x20, 0xFD, 0xC9};
    const uint8_t entrances[] = {0, 2, 4, 6, 7, 9};
    Random random{40};
    for (unsigned address = 0xFF80; address <= 0xFFF4; ++address) for (const uint8_t entrance : entrances) {
        const uint16_t at = uint16_t(random(4) ? address : 0xC100 + random(0x1000));
        Console plain(rom), fast(rom);
        const uint8_t page = uint8_t(random(256)), count = uint8_t(random(256)), a = uint8_t(random(256));
        for (Console* m : {&plain, &fast}) {
            for (unsigned k = 0; k < sizeof routine; ++k) m->put(uint16_t(at + k), k == 1 ? page : k == 5 ? count : routine[k]);
            m->c.sp = 0xDF00;
            m->put(0xDF00, 0x5A);                                  // where it returns to: a JR to itself in the ROM, below
            m->put(0xDF01, 0x3F);
            m->c.a = a;
            m->c.pc = uint16_t(at + entrance);
        }
        fast.c.program = kTwice[2].first;
        const uint64_t until = (random(300) + 1) * 8;
        run(plain.c, until);
        run(fast.c, until);
        const bool good = same_state(fast.c, plain.c, "transfer", "anywhere") && fast.accesses == plain.accesses;
        CHECK(good);
        // In the ROM the program has nothing at 3F5A: only that is interpreted.
        if (fast.c.pc >= 0x8000) CHECK_EQ(fast.interpreted, 0u);
        if (!good) std::printf("  at %04X, from %04X\n", at, at + entrance);
    }
}

TEST_MAIN_BEGIN
RUN(run_trace_translate_again);
RUN(traces);
RUN(cut_anywhere);
RUN(transfer_routine_anywhere);
TEST_MAIN_END
