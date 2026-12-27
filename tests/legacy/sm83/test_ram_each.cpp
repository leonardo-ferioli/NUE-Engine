// Every instruction but HALT and STOP, translated as code in memory: one call of the generated function against one instruction of the interpreter, from 64 states. In one block the operands are others in every state
// than the ones that the tool saw, so they have to be read when the instruction runs; in the other they are part of what is compared, and writes often go to the instruction itself.
#include "nue_test.h"
#include "trace_each.hpp"
#include "trace_support.hpp"

#include "sm83_ram_each.h"

#include <algorithm>

using namespace nue::legacy::sm83;
using namespace nue::legacy::sm83::test;

static void fill(Context& c, uint32_t seed, uint16_t pc) {
    Random random{seed};
    // One in four is an address near the instruction.
    const auto address = [&] { const uint32_t near_it = pc + random(6) - 1; return random(4) ? random(0x10000) : near_it; };
    c.a = uint8_t(random(256));
    c.f = uint8_t(random(16) << 4);
    set_bc(c, address());
    set_de(c, address());
    set_hl(c, address());
    c.sp = uint16_t(address());
    c.pc = pc;
    c.ime = uint8_t(random(2));
    c.ei_delay = 0;
    c.ie = uint8_t(random(256));
    c.iflag = uint8_t(random(256));
    c.mcycle = random(4) ? 8 : 4;
    c.rom_bank[0] = 0;
    c.rom_bank[1] = 1;
    c.now = uint64_t(random(100)) * 8;
}

TEST_CASE(every_instruction) {
    const EachInMemory each = each_in_memory();
    CHECK_EQ(each.cases.size(), size_t(498));
    const std::vector<uint8_t> rom = read_bytes(NUE_GUEST_DIR_sm83_ram_each "/sm83_ram_each.gb");
    CHECK_EQ(rom.size(), size_t(0x8000));
    char message[200] = "";
    CHECK(check_program(sm83_ram_each_program, rom.data(), rom.size(), message, sizeof message));
    if (rom.size() != 0x8000 || !std::equal(each.bytes.begin(), each.bytes.end(), rom.begin() + 0x4000)) { CHECK(!"the ROM is of another test"); return; }

    Console plain(rom), fast(rom);
    fast.c.program = &sm83_ram_each_program;
    unsigned bad = 0;
    for (const uint16_t block : {kChanging, kFixed}) for (const InMemory& k : each.cases) {
        const uint16_t pc = uint16_t(block + k.offset);
        bool good = true;
        for (unsigned state = 0; state < 64 && good; ++state) {
            Random operands{uint32_t(pc) * 64 + state};
            uint8_t bytes[4] = {};
            for (unsigned n = 0; n <= k.length; ++n) {             // with the RET
                const bool operand = block == kChanging && k.opcode < 0x100 && n > 0 && n < k.length;
                bytes[n] = operand ? uint8_t(operands(256)) : each.bytes[size_t(k.offset) + n];
            }
            for (Console* m : {&plain, &fast}) {
                for (unsigned n = 0; n <= k.length; ++n) m->put(uint16_t(pc + n), bytes[n]);
                m->forget();
                fill(m->c, uint32_t(pc) * 64 + state, pc);
            }
            plain.c.deadline = UINT64_MAX;
            plain.expect_fetch(plain.c);
            step(plain.c);
            const bool attention = plain.c.deadline == 0;

            Function* const f = lookup(fast.c);
            good = f != nullptr;
            if (!f) { std::printf("  %04X, %s, has no translation\n", pc, isa::text(k.opcode).c_str()); break; }
            const bool over = state & 1;
            fast.c.deadline = over ? 0 : plain.c.now;
            f(fast.c);
            const char* field = difference(fast.c, plain.c);
            if (!field && !over && (fast.c.deadline == 0) != attention) field = "deadline";
            if (!field && fast.accesses != plain.accesses) field = "bus";
            if (!field) continue;
            good = false;
            if (++bad > 20) continue;
            std::printf("  %04X: %s (%02X %02X %02X): %s differs (a %02X %02X, f %02X %02X, hl %04X %04X, sp %04X %04X, pc %04X %04X, now %llu %llu)\n", pc, isa::text(k.opcode).c_str(), bytes[0], bytes[1], bytes[2], field, fast.c.a,
                        plain.c.a, fast.c.f, plain.c.f, hl(fast.c), hl(plain.c), fast.c.sp, plain.c.sp, fast.c.pc, plain.c.pc, static_cast<unsigned long long>(fast.c.now), static_cast<unsigned long long>(plain.c.now));
            if (fast.accesses != plain.accesses) print_difference(fast.accesses, plain.accesses);
        }
        CHECK(good);
    }
    CHECK(fast.memory() == plain.memory());
}

// The block is taken only while its bytes are there, and an operand that does not change is one of them.
TEST_CASE(other_bytes) {
    const EachInMemory each = each_in_memory();
    const std::vector<uint8_t> rom = read_bytes(NUE_GUEST_DIR_sm83_ram_each "/sm83_ram_each.gb");
    if (rom.size() != 0x8000) { CHECK(false); return; }
    Console m(rom);
    m.c.program = &sm83_ram_each_program;
    for (const uint16_t block : {kChanging, kFixed}) for (const InMemory& k : each.cases) {
        const uint16_t pc = uint16_t(block + k.offset);
        for (unsigned n = 0; n <= k.length; ++n) m.put(uint16_t(pc + n), each.bytes[size_t(k.offset) + n]);
        m.c.pc = pc;
        CHECK(lookup(m.c) != nullptr);
        for (unsigned n = 0; n < k.length; ++n) {
            const uint8_t was = m.byte(uint16_t(pc + n));
            m.put(uint16_t(pc + n), uint8_t(was ^ 0x40));
            const bool operand = k.opcode < 0x100 && n > 0;
            CHECK((lookup(m.c) != nullptr) == (operand && block == kChanging));
            m.put(uint16_t(pc + n), was);
        }
        if (k.length == 1) continue;
        m.c.pc = uint16_t(pc + 1);                                 // in the middle of an instruction
        CHECK(lookup(m.c) == nullptr);
    }
}

TEST_MAIN_BEGIN
RUN(every_instruction);
RUN(other_bytes);
TEST_MAIN_END
