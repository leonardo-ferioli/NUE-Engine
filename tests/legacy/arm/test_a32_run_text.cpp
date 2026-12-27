// What a stop says: where the guest was, who waits for it, and which option of the recompiler puts a function where none is.
#include "a32/landing/hand.hpp"
#include "nue_legacy/guest_memory.hpp"

using namespace hand;

static void nothing(A32Context& c, uint8_t*) { c.r[15] = c.r[14]; }
static uint32_t g_goes_to;
static void goes(A32Context& c, uint8_t*) { c.r[15] = g_goes_to; }

static const A32Entry kRows[] = {{kRam + 0x100, &nothing}, {kRam + 0x201, &nothing}, {kRam + 0x300, &goes}};
static const A32Module kRom = module_of("rom", kRows);

static void put(uint8_t* ram) {                                             // ram: of kRam
    const auto word = [&](uint32_t at, uint32_t v) { std::memcpy(ram + at, &v, 4); };
    const auto half = [&](uint32_t at, uint16_t v) { std::memcpy(ram + at, &v, 2); };
    word(0x110, 0xEB000000);                                                // bl
    word(0x114, 0xE1A00000);                                                // mov r0, r0
    word(0x120, 0xE12FFF33);                                                // blx r3
    word(0x130, 0xE1A0E00F);                                                // mov lr, pc
    word(0x134, 0xE12FFF13);                                                // bx r3
    half(0x210, 0xF000);                                                    // bl
    half(0x212, 0xF802);
    half(0x21A, 0x4798);                                                    // blx r3
    half(0x220, 0xF000);                                                    // blx label
    half(0x222, 0xE802);
}
static void missing(A32Context& c, uint8_t* base) {
    const auto goes_to = [&](uint32_t key) {
        g_goes_to = key;
        c.r[13] = kStackTop;
        return stopped([&] { a32_call(c, base, kRam + 0x300, {}); });
    };
    const auto landing = [&](uint32_t offset) {
        char option[64];
        std::snprintf(option, sizeof option, "landing_points = [0x%x], or landings = \"all\"", kRam + offset);
        const std::string said = goes_to(kRam + offset);
        return has(said, option) && has(said, "behind a call in rom");
    };
    CHECK(landing(0x114) && landing(0x124) && landing(0x138) && landing(0x215) && landing(0x21D) && landing(0x225));
    const std::string middle = goes_to(kRam + 0x118);
    CHECK(has(middle, "00100118 (arm)") && has(middle, "The function before it in rom begins at 00100100") && has(middle, "entries = [0x100118]") && has(middle, "landing_points = [0x100118]"));
    CHECK(has(goes_to(kRam + 0x209), "begins at 00100200") && has(goes_to(kRam + 0x209), "entries = [0x100209]"));
    CHECK(has(goes_to(0x00800000), "Add 0x800000 to `entries`") && has(goes_to(0x00800001), "(thumb)"));
}
TEST_CASE(what_is_missing) {
    Machine m;
    m.code.attach(kRom);
    put(m.ram.data());
    missing(m.c, nullptr);
    m.c.code = nullptr;
    CHECK(has(stopped([&] { a32_call(m.c, nullptr, 0x100, {}); }), "no table of functions"));
}
TEST_CASE(what_is_missing_in_flat_memory) {
    nue::legacy::ArenaConfig config;
    config.arena_size = 0x40000000;
    config.alloc_begin = 0x20000000;
    config.alloc_end = 0x30000000;
    const std::unique_ptr<nue::legacy::ArenaMemory> memory = nue::legacy::ArenaMemory::create(config);
    CHECK(memory && memory->commit(kRam, kRamBytes, nue::legacy::kPageReadWrite) == NUE_OK);
    if (!memory) return;
    Machine m;
    m.code.attach(kRom);
    put(memory->base() + kRam);
    missing(m.c, memory->base());
}

TEST_CASE(what_the_guest_was_doing) {
    Machine m;
    m.code.attach(kRom);
    m.host.name = [](A32Context&, uint32_t address, char* text, uint32_t bytes) {
        if (address < kRam + 0x200) return false;
        std::snprintf(text, bytes, "Sound_Update + 0x%x", address - (kRam + 0x200));
        return true;
    };
    A32Context& c = m.c;
    CHECK_STR(a32_where(c, kRam + 0x211).c_str(), "00100210 Sound_Update + 0x10 (rom, 0x10 behind 00100200)");
    CHECK_STR(a32_where(c, kRam + 0x100).c_str(), "00100100 (rom)");
    for (uint32_t n = 0; n < 16; ++n) c.r[n] = 0x01010101 * n;
    c.r[15] = kRam + 0x100;
    c.z = 1;
    const auto wait = [&](uint32_t key, uint32_t sp) { c.frames[c.depth++] = {key, sp}; };
    wait(kA32HostKey, 0x700);
    for (uint32_t n = 0; n < 5; ++n) { wait(kRam + 0x110, 0x600 - n * 16); wait(kRam + 0x221, 0x5F8 - n * 16); }       // two functions that call each other
    wait(kRam + 0x130, 0x100);
    CHECK_STR(a32_backtrace(c).c_str(),
              "  r0  00000000 01010101 02020202 03030303 04040404 05050505 06060606 07070707\n"
              "  r8  08080808 09090909 0a0a0a0a 0b0b0b0b 0c0c0c0c 0d0d0d0d 0e0e0e0e 00100100\n"
              "  n 0 z 1 c 0 v 0, mode 1f, 12 calls wait; went last to 00100100 (rom)\n"
              "  from 00100130 (rom, 0x30 behind 00100100), sp 00000100\n"
              "  from 00100220 Sound_Update + 0x20 (rom, 0x20 behind 00100200), sp 000005b8\n"
              "  from 00100110 (rom, 0x10 behind 00100100), sp 000005c0\n"
              "  ... the same 4 more times\n"
              "  from the host, sp 00000700\n");
    CHECK(has(a32_backtrace(c, 1), "from 00100130 (rom, 0x30 behind 00100100), sp 00000100\n  ... and 11 more\n"));
    CHECK(a32_awaits(c, kRam + 0x130, 0x100) && !a32_awaits(c, kRam + 0x130, 0x104) && a32_awaits(c, kA32HostKey, 0x700));
    c.depth = 0;

    // the default host ends its sentences with it
    CHECK(has(stopped([&] { c.host->stop(c, A32Stop::SwitchMiss, kRam + 0x204, 9); }), "an index outside the jump table at 00100204 Sound_Update + 0x4 (rom, 0x4 behind 00100200) (9; r14 0e0e0e0e)\n  r0"));
    CHECK(has(stopped([&] { c.host->read(c, 0x04000130, 2); }), "a load of 2 bytes at 04000130, where there is nothing (r14 0e0e0e0e)\n  r0"));
    CHECK(has(stopped([&] { c.host->svc(c, nullptr, 0x2B); }), "system call 0x2b before 00100100"));
    CHECK(has(stopped([&] { c.host->coprocessor_write(c, 15, 0, 7, 0, 4, 1); }), "writes 00000001 to coprocessor 15, register c7, c0 (0, 4)"));
}

TEST_MAIN_BEGIN
RUN(what_is_missing);
RUN(what_is_missing_in_flat_memory);
RUN(what_the_guest_was_doing);
TEST_MAIN_END
