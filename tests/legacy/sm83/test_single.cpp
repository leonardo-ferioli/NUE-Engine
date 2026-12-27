// Every instruction but HALT and STOP, translated: four of each with other operands, 64 states by chance for each, one call of the generated function against one instruction of the interpreter from the same state.
// Registers, flags, time, interrupts and every access with its machine cycle have to be the same. (That the interpreter is right is what test_ops and test_interpreter show.)
#include "emit_single.hpp"
#include "nue_test.h"

#include "sm83_single.h"

using namespace nue::legacy::sm83;
using namespace nue::legacy::sm83::test;

static void fill(Context& c, uint32_t seed, uint16_t pc) {
    Random random{seed};
    c.a = uint8_t(random(256));
    c.f = uint8_t(random(16) << 4);
    set_bc(c, random(0x10000));
    set_de(c, random(0x10000));
    set_hl(c, random(0x10000));
    c.sp = uint16_t(random(0x10000));
    c.pc = pc;
    c.ime = uint8_t(random(2));
    c.ei_delay = 0;
    c.ie = uint8_t(random(256));
    c.iflag = uint8_t(random(256));
    c.mcycle = random(4) ? 8 : 4;
    c.rom_bank[0] = 0;
    c.rom_bank[1] = 1;                                             // whatever the instruction before wrote there
    c.now = uint64_t(random(100)) * 8;
}

TEST_CASE(every_instruction) {
    const SingleCartridge s = single_cartridge();
    const std::vector<uint8_t> rom = read_bytes(NUE_GUEST_DIR_sm83_single "/sm83_single.gb");
    CHECK(rom == s.rom);                                           // what was translated is what the cases below are about
    char message[200] = "";
    CHECK(check_program(sm83_single_program, rom.data(), rom.size(), message, sizeof message));
    CHECK_EQ(s.cases.size(), size_t(498 * 4));
    if (rom != s.rom) return;

    Recorder plain(rom), fast(rom);
    fast.c.program = &sm83_single_program;
    Random random{498};
    for (unsigned a = 0x8000; a < 0xFFFF; ++a) {
        const uint8_t v = uint8_t(random(256));
        write(plain.c, uint16_t(a), v);
        write(fast.c, uint16_t(a), v);
    }
    unsigned bad = 0;
    for (const Case& k : s.cases) {
        bool good = true;
        for (unsigned state = 0; state < 64 && good; ++state) {
            for (Recorder* m : {&plain, &fast}) {
                m->forget();
                fill(m->c, uint32_t(k.address) * 64 + state, k.address);
            }
            plain.c.deadline = UINT64_MAX;
            plain.expect_fetch(plain.c);
            step(plain.c);
            const bool attention = plain.c.deadline == 0;
            if (plain.accesses.empty() && (isa::row(k.opcode).flags & (isa::kReads | isa::kWrites))) { good = false; std::printf("  %04X: no access was seen\n", k.address); break; }      // or there would be nothing to compare

            Function* const f = lookup(fast.c);
            good = f != nullptr;
            if (!f) { std::printf("  %04X has no translation\n", k.address); break; }
            // One instruction in two ways: with the time over before it begins, and with the time over at its end. The second one shows also whether it asked for the loop to look.
            const bool over = state & 1;
            fast.c.deadline = over ? 0 : plain.c.now;
            f(fast.c);
            const char* field = difference(fast.c, plain.c);
            if (!field && !over && (fast.c.deadline == 0) != attention) field = "deadline";
            if (!field && fast.accesses != plain.accesses) field = "bus";
            if (!field) continue;
            good = false;
            if (++bad > 20) continue;
            std::printf("  %04X: %s: %s differs (a %02X %02X, f %02X %02X, bc %04X %04X, de %04X %04X, hl %04X %04X, sp %04X %04X, pc %04X %04X, now %llu %llu)\n", k.address, isa::text(k.opcode).c_str(), field, fast.c.a, plain.c.a,
                        fast.c.f, plain.c.f, bc(fast.c), bc(plain.c), de(fast.c), de(plain.c), hl(fast.c), hl(plain.c), fast.c.sp, plain.c.sp, fast.c.pc, plain.c.pc,
                        static_cast<unsigned long long>(fast.c.now), static_cast<unsigned long long>(plain.c.now));
            if (fast.accesses != plain.accesses) print_difference(fast.accesses, plain.accesses);
        }
        CHECK(good);
    }
    CHECK(fast.memory() == plain.memory());
}

TEST_MAIN_BEGIN
RUN(every_instruction);
TEST_MAIN_END
