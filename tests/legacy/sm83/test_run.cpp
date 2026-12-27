// The run loop, by interpretation alone: the guests of guests.hpp end with the registers, memory, time and bus that the model gives; cut at any time they end the same; two machines do not disturb each other; a
// machine that sleeps, is stopped or locked still reaches the time it was asked for.
#include "asm/assembler.hpp"
#include "cartridge.hpp"
#include "guests.hpp"
#include "nue_test.h"

#include <memory>

using namespace nue::legacy::sm83;
using namespace nue::legacy::sm83::test;

static void check(const Guest& g, Cartridge& m, bool bus) {
    const int before = nue_test::failures();
    const Context& c = m.c;
    CHECK_EQ(int(ops::af(c)), int(g.af));
    CHECK_EQ(int(bc(c)), int(g.bc));
    CHECK_EQ(int(de(c)), int(g.de));
    CHECK_EQ(int(hl(c)), int(g.hl));
    CHECK_EQ(int(c.sp), int(g.end_sp));
    CHECK_EQ(int(c.pc), int(g.pc));
    CHECK_EQ(int(c.ime), int(g.ime));
    CHECK_EQ(int(c.rom_bank[1]), int(g.bank));
    CHECK_EQ(c.now, uint64_t(g.cycles) * 8);
    std::string memory;
    const std::vector<uint8_t> bytes = m.memory();
    for (unsigned a = 0x8000; a < 0xFFFF; ++a) if (bytes[a]) {
        char text[16];
        std::snprintf(text, sizeof text, "%s%04X=%02X", memory.empty() ? "" : " ", a, bytes[a]);
        memory += text;
    }
    CHECK_STR(memory.c_str(), g.memory);
    if (bus) CHECK(m.bus_hash() == g.bus);
    if (nue_test::failures() != before) std::printf("  guest %s\n", g.name);
}

TEST_CASE(guests) {
    for (const Guest& g : kGuests) {
        const std::vector<uint8_t> rom = make_rom(g.source, 4);
        CHECK(rom_hash(rom.data(), rom.size()) == g.rom);           // the assembler made what the model ran
        for (const bool direct : {false, true}) {
            Cartridge m(rom, direct);
            prepare(m, g);
            m.watch();
            run(m.c, uint64_t(g.cycles) * 8);
            check(g, m, !direct);
            CHECK_EQ(m.interpreted, g.instructions);
        }
    }
}

TEST_CASE(cut_anywhere) {
    uint32_t state = 83;
    const auto random = [&](uint32_t n) { state = state * 1664525u + 1013904223u; return (state >> 16) % n; };
    for (const Guest& g : kGuests) {
        const std::vector<uint8_t> rom = make_rom(g.source, 4);
        Cartridge whole(rom);
        prepare(whole, g);
        run(whole.c, 600 * 8);
        const std::vector<uint8_t> memory = whole.memory();
        const uint64_t bus = whole.bus_hash();
        for (unsigned attempt = 0; attempt < 50; ++attempt) {
            Cartridge m(rom);
            prepare(m, g);
            for (uint64_t at = 0; at < 600 * 8;) { at += 1 + random(40 * 8); run(m.c, at < 600 * 8 ? at : 600 * 8); }
            const bool same = m.c.pc == whole.c.pc && m.c.sp == whole.c.sp && ops::af(m.c) == ops::af(whole.c) && hl(m.c) == hl(whole.c) && m.c.now == whole.c.now && m.memory() == memory && m.bus_hash() == bus;
            if (!same) std::printf("  guest %s, attempt %u\n", g.name, attempt);
            CHECK(same);
            if (!same) break;
        }
    }
}

TEST_CASE(two_machines) {
    const Guest &a = kGuests[0], &b = kGuests[2];
    Cartridge one(make_rom(a.source, 4)), two(make_rom(b.source, 4));
    prepare(one, a);
    prepare(two, b);
    for (uint64_t at = 0; at < 200 * 8; at += 24) {
        run(one.c, at < a.cycles * 8u ? at : a.cycles * 8u);
        run(two.c, at < b.cycles * 8u ? at : b.cycles * 8u);
    }
    check(a, one, true);
    check(b, two, true);
}

TEST_CASE(time_goes_on_without_the_processor) {
    Cartridge asleep(make_rom("@0:0100\nHALT\nNOP\n", 4)), stopped(make_rom("@0:0100\nSTOP\nNOP\nNOP\n", 4)), locked(make_rom("@0:0100\nDB DD\n", 4));
    for (Cartridge* m : {&asleep, &stopped, &locked}) {
        run(m->c, 100000);
        CHECK(m->c.now >= 100000 && m->c.now < 100008);
    }
    CHECK_EQ(int(asleep.c.halted), 2);
    CHECK_EQ(int(stopped.c.pc), 0x102);
    CHECK_EQ(int(locked.c.locked), 1);
    stopped.c.stopped = 0;                                         // a button
    attention(stopped.c);
    run(stopped.c, stopped.c.now + 8);
    CHECK_EQ(int(stopped.c.pc), 0x103);
    Cartridge fast(make_rom("@0:0100\nloop:\nJR loop\n", 4));
    fast.c.mcycle = 4;                                             // double speed: the same instructions in half the time
    run(fast.c, 1200);
    CHECK_EQ(fast.c.now, uint64_t(1200));
}

// A translation written by hand, in the form of recomp.h, of a loop in bank 1 and of a routine that is copied to memory: found, entered in the middle, and left alone when it is not what is there.
#include "nue_legacy/sm83/recomp.h"
static void loop_4000(Context& c) {                                // DEC B; JR NZ,4000; RET
    switch (c.pc) { case 0x4000: goto E_4000; case 0x4001: goto E_4001; case 0x4003: goto E_4003; default: step(c); return; }
L_4000: SM83_BOUNDARY(0x4000)
E_4000: { tick(c, 1); c.b = ops::dec(c, c.b); }
    SM83_BOUNDARY(0x4001)
E_4001: { tick(c, 2); if (ops::when<0>(c)) { tick(c, 1); goto L_4000; } }
    SM83_BOUNDARY(0x4003)
E_4003: { tick(c, 1); const uint16_t to = ops::pop(c); tick(c, 1); SM83_LEAVE(to) }
}
static void add_c000(Context& c) {                                 // LD A,n (the program changes n); ADD A,B; LD B,A; RET
    switch (c.pc) { case 0xC000: goto E_C000; default: step(c); return; }
E_C000: { c.a = peek(c, 0xC001); tick(c, 2); }
    SM83_BOUNDARY(0xC002)
    { tick(c, 1); ops::add(c, c.b); }
    { tick(c, 1); c.b = c.a; }
    { tick(c, 1); const uint16_t to = ops::pop(c); tick(c, 1); SM83_LEAVE(to) }
}

TEST_CASE(translated_code) {
    const std::vector<uint8_t> rom = make_rom("@0:0100\nLD SP,DFFE\nLD B,0A\nCALL 4000\nend:\nJR end\n@1:4000\nloop:\nDEC B\nJR NZ,loop\nRET\n", 4);
    static uint16_t page[256] = {};
    page[0] = page[1] = page[3] = 1;
    static const uint16_t* view[64] = {page};
    static const uint16_t* const* views[2 * kBanks] = {};
    views[kBanks + 1] = view;                                      // window 4000, bank 1
    static Function* const functions[] = {nullptr, loop_4000};
    static const uint8_t bytes[] = {0x3E, 0x05, 0x80, 0x47, 0xC9}, mask[] = {0xFF, 0, 0xFF, 0xFF, 0xFF};
    static const RamBlock blocks[] = {{0xC000, 5, bytes, mask, 0, add_c000}};
    Program p = {kProgramVersion, uint32_t(sizeof(Context)), {uint32_t(rom.size()), rom_hash(rom.data(), rom.size())}, views, functions, blocks, 1};
    char message[200] = "";
    CHECK(check_program(p, rom.data(), rom.size(), message, sizeof message));

    Cartridge plain(rom), fast(rom);
    fast.c.program = &p;
    fast.watch();
    run(plain.c, 100 * 8);
    run(fast.c, 100 * 8);
    CHECK_EQ(int(fast.c.b), 0);
    CHECK_EQ(int(fast.c.sp), int(plain.c.sp));
    CHECK(plain.bus_hash() != fast.bus_hash());                    // translated code does not read its own instructions
    CHECK_EQ(plain.c.now, fast.c.now);
    CHECK_EQ(int(plain.c.pc), int(fast.c.pc));
    CHECK(fast.interpreted > 3 && fast.interpreted < 30);          // everything but the loop

    Cartridge cut(rom);                                            // one instruction at a time: a call always runs one
    cut.c.program = &p;
    for (unsigned i = 1; i <= 100; ++i) run(cut.c, i * 8);
    CHECK_EQ(cut.c.now, plain.c.now);
    CHECK_EQ(int(cut.c.pc), int(plain.c.pc));

    fast.c.rom_bank[1] = 2;                                        // other code is there
    fast.c.pc = 0x4000;
    CHECK(lookup(fast.c) == nullptr);
    fast.c.rom_bank[1] = 1;
    CHECK(lookup(fast.c) == loop_4000);
    fast.c.pc = 0x4002;                                            // the operand of the jump: nobody goes there
    CHECK(lookup(fast.c) == nullptr);

    const Guest& g = kGuests[6];                                   // patched_operand
    Cartridge patched(make_rom(g.source, 4));
    prepare(patched, g);
    patched.c.program = &p;                                        // its ROM part has no translation in this program's bank 0
    patched.watch();
    run(patched.c, uint64_t(g.cycles) * 8);
    check(g, patched, false);
    CHECK_EQ(patched.interpreted, g.instructions - 8);             // two calls of four instructions ran translated
    patched.c.pc = 0xC000;
    CHECK(lookup(patched.c) == add_c000);
    write(patched.c, 0xC002, 0x90);                                // SUB A,B: another opcode
    CHECK(lookup(patched.c) == nullptr);

    std::vector<uint8_t> other = rom;
    other[0x150] = 1;
    CHECK(!check_program(p, other.data(), other.size(), message, sizeof message));
    CHECK(std::strstr(message, "not the ROM") != nullptr);
    p.context_bytes = 1;
    CHECK(!check_program(p, rom.data(), rom.size(), message, sizeof message));
}

TEST_MAIN_BEGIN
RUN(guests);
RUN(cut_anywhere);
RUN(two_machines);
RUN(time_goes_on_without_the_processor);
RUN(translated_code);
TEST_MAIN_END
