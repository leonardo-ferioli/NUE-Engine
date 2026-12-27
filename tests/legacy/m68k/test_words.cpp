// Each of the 65,536 words: whether it is an instruction, how long it is and how long it takes, against the tables of the manual (words_map.hpp); then the same words for the user, who may not run nine kinds of them.
#include "m68k_support.hpp"
#include "words_map.hpp"

using namespace m68k_test;

namespace {

// Every word of the memory but the vectors is 2: every displacement, every immediate, every operand. So nothing is odd, no divisor is 0, and every sum of the tables is a fixed number.
struct Twos : Machine {
    Twos() {
        for (uint32_t i = 0; i < Memory::kSize; i += 2) memory.put(i, 2, 2);
        for (unsigned i = 2; i < 64; ++i) memory.vector(i, handler(i));
        memory.logs = true;
        for (unsigned i = 0; i < 8; ++i) {
            r.d[i] = 2;
            r.a[i] = 0x10000 + 0x1000 * i;
        }
        r.ssp = r.a[7];
    }
    // Runs one word and puts the memory back.
    int one(unsigned word, Registers& after_it) {
        memory.log.clear();
        memory.put(kCode, word, 2);
        cpu.set_registers(r);
        const int clocks = cpu.run(1);
        after_it = cpu.registers();
        for (const Access& access : memory.log) {
            if (access.kind != 'w') continue;
            const uint32_t even = access.address & ~1u;
            memory.put(even, even >= 8 && even < 256 ? handler(even / 4) >> (even & 2 ? 0 : 16) & 0xFFFF : 2, 2);
        }
        return clocks;
    }
};

bool holds(unsigned condition) {                                    // with all flags clear: t hi cc ne vc pl ge gt
    return condition % 2 == 0;
}

struct Expected { bool valid; int clocks; uint32_t pc; };
constexpr uint32_t kElsewhere = 0xFFFFFFFF;                         // it jumps: the program counter is another test's

Expected expected(unsigned word, int& rows) {
    const unsigned mode = mode_index(word);
    Expected e = {false, 34, 0};
    rows = 0;
    for (const Row& row : kRows) {
        if (!fits(row, word)) continue;
        ++rows;
        e.valid = true;
        const int* const fetch = row.bytes == 4 ? kLongTime : kShortTime;
        const int words = 1 + row.words + (row.modes ? words_of(mode, row.bytes) : 0);
        e.pc = kCode + 2 * uint32_t(words);
        switch (row.time) {
        case Time::plain: e.clocks = !row.modes || mode == 0 ? row.d : mode == 1 ? row.a : row.memory + fetch[mode]; break;
        case Time::immediate_d: e.clocks = mode == 0 ? row.d : mode == 1 ? row.a : (mode == 11 ? row.d : row.memory) + fetch[mode]; break;
        case Time::table: e.clocks = row.table[mode] + row.memory; break;
        case Time::count: {
            const int field = word >> 9 & 7;
            e.clocks = row.d + 2 * (word & 0x20 ? 2 : field ? field : 8);
            break;
        }
        case Time::set: e.clocks = mode == 0 ? (holds(word >> 8 & 15) ? 6 : 4) : row.memory + fetch[mode]; break;
        case Time::loop:
            e.clocks = holds(word >> 8 & 15) ? 12 : 10;
            if (!holds(word >> 8 & 15)) e.pc = kCode + 4;                                // 2 behind the word with the displacement, which is where it would go anyway
            break;
        case Time::branch: {
            const unsigned condition = word >> 8 & 15;
            const uint32_t displacement = word & 0xFF ? uint32_t(int32_t(int8_t(word & 0xFF))) : 2;
            const bool goes = condition < 2 || holds(condition);                          // bra, bsr
            e.clocks = condition == 1 ? 18 : goes ? 10 : word & 0xFF ? 8 : 12;
            e.pc = goes ? kCode + 2 + displacement : kCode + (word & 0xFF ? 2 : 4);
            if (goes && (displacement & 1)) e = {true, kNone, handler(3)};
            break;
        }
        case Time::move: {
            const unsigned to = (word >> 6 & 7) < 7 ? word >> 6 & 7 : 7 + (word >> 9 & 7);
            e.clocks = fetch[mode] + (row.bytes == 4 ? kLongStore : kShortStore)[to];
            e.pc += 2 * uint32_t(words_of(to, 0));
            break;
        }
        }
        const bool jumps = row.table == kJmp || row.table == kJsr || (word & 0xFFF0) == 0x4E40 || word == 0x4E73 || word == 0x4E75 || word == 0x4E77;
        if (jumps) e.pc = kElsewhere;
    }
    if (!e.valid) e.pc = handler(word >> 12 == 0xA ? 10 : word >> 12 == 0xF ? 11 : 4);
    return e;
}

TEST_CASE(every_word) {
    Twos m;
    int instructions = 0, told = 0;
    for (unsigned word = 0; word < 0x10000; ++word) {
        int rows = 0;
        const Expected e = expected(word, rows);
        if (rows > 1) { std::printf("  %04X is in %d rows\n", word, rows); ++nue_test::failures(); }
        instructions += rows == 1;
        Registers now;
        const int clocks = m.one(word, now);
        const bool good = (e.clocks == kNone || clocks == e.clocks) && (e.pc == kElsewhere || now.pc == e.pc);
        ++nue_test::checks();
        if (good) continue;
        ++nue_test::failures();
        if (++told <= 40) std::printf("  FAIL %04X (%s): %d clocks and pc %08X, expected %d and %08X\n", word, e.valid ? "an instruction" : "none", clocks, unsigned(now.pc), e.clocks, unsigned(e.pc));
    }
    std::printf("  %d of 65536 words are instructions\n", instructions);
    CHECK_EQ(told, 0);
}

TEST_CASE(what_the_user_may_not) {
    Twos m;
    m.r.sr = 0;
    m.r.ssp = kStack;
    int refused = 0;
    for (unsigned word = 0; word < 0x10000; ++word) {
        int rows = 0;
        const Expected e = expected(word, rows);
        const bool to_sr = word == 0x007C || word == 0x027C || word == 0x0A7C || ((word & 0xFFC0) == 0x46C0 && e.valid);
        const bool privileged = to_sr || (word & 0xFFF0) == 0x4E60 || word == 0x4E70 || word == 0x4E72 || word == 0x4E73;
        Registers now;
        const int clocks = m.one(word, now);
        CHECK_EQ(now.pc == handler(8), privileged);
        if (!privileged) continue;
        ++refused;
        CHECK_EQ(clocks, 34);
        CHECK_EQ(now.sr, 0x2000);
        CHECK_EQ(now.ssp, kStack - 6);
    }
    CHECK_EQ(refused, 3 + 53 + 16 + 3);                             // move to sr has 53 operands: 8 data registers, five modes with 8 address registers, xxx.w, xxx.l, two relative to the program counter, and a number
}

}  // namespace

TEST_MAIN_BEGIN
    RUN(every_word);
    RUN(what_the_user_may_not);
TEST_MAIN_END
