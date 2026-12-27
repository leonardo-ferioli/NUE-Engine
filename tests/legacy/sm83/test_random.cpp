// Straight code by chance, translated and interpreted: whole runs of a cartridge with some 7,000 instructions (emit_random.hpp) from states by chance, with interrupts at times by chance, that end with the same
// registers, memory, time and accesses; and the same when the translated one is cut anywhere.
#include "emit_random.hpp"
#include "nue_test.h"

#include "sm83_random.h"

#include <algorithm>

using namespace nue::legacy::sm83;
using namespace nue::legacy::sm83::test;

static constexpr uint64_t kUntil = 60000 * 8;

static void start(Recorder& m, uint32_t seed) {
    Random random{seed};
    for (unsigned a = 0x8000; a < 0xFFFF; ++a) write(m.c, uint16_t(a), uint8_t(random(256)));
    Context& c = m.c;
    c.now = 0;
    c.deadline = 0;
    c.a = uint8_t(random(256));
    c.f = uint8_t(random(16) << 4);
    set_bc(c, random(0x10000));
    set_de(c, random(0x10000));
    set_hl(c, random(0x10000));
    c.sp = uint16_t(0xC800 + random(0x1000));
    c.ie = uint8_t(random(32));
    c.iflag = 0;
    c.mcycle = random(3) ? 8 : 4;
    for (unsigned n = 0; n < 60; ++n) m.requests.push_back({random(30000 * 8), uint8_t(1u << random(5))});
    std::sort(m.requests.begin(), m.requests.end());
    m.forget();
}

static bool compare(Recorder& m, Recorder& plain, uint32_t seed) {
    const char* field = difference(m.c, plain.c);
    if (!field && m.memory() != plain.memory()) field = "memory";
    if (!field && m.accesses != plain.accesses) field = "bus";
    if (!field) return true;
    std::printf("  state %u: %s differs (pc %04X %04X)\n", unsigned(seed), field, m.c.pc, plain.c.pc);
    print_difference(m.accesses, plain.accesses);
    return false;
}

TEST_CASE(whole_runs) {
    const RandomCartridge cartridge;
    const std::vector<uint8_t> rom = read_bytes(NUE_GUEST_DIR_sm83_random "/sm83_random.gb");
    CHECK(rom == cartridge.rom());
    CHECK(cartridge.instructions() > 6000);
    char message[200] = "";
    CHECK(check_program(sm83_random_program, rom.data(), rom.size(), message, sizeof message));
    if (rom.size() != 0x10000) return;

    for (uint32_t seed = 1; seed <= 24; ++seed) {
        Recorder plain(rom), fast(rom);
        start(plain, seed);
        start(fast, seed);
        fast.c.program = &sm83_random_program;
        run(plain.c, kUntil);
        run(fast.c, kUntil);
        CHECK_EQ(int(plain.c.pc), int(RandomCartridge::kEnd));     // the program came to its end
        CHECK_EQ(fast.interpreted, 0u);
        CHECK(plain.interpreted > 5000);
        CHECK(plain.accesses.size() > 500);
        CHECK(compare(fast, plain, seed));

        if (seed > 8) continue;
        Random random{seed};
        for (unsigned attempt = 0; attempt < 4; ++attempt) {
            Recorder cut(rom);
            start(cut, seed);
            cut.c.program = &sm83_random_program;
            for (uint64_t at = 0; at < kUntil;) { at += 1 + random(attempt ? 200 * 8 : 8); run(cut.c, std::min(at, kUntil)); }
            CHECK(compare(cut, plain, seed));
        }
    }
}

TEST_MAIN_BEGIN
RUN(whole_runs);
TEST_MAIN_END
