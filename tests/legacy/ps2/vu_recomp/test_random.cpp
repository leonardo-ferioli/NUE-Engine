// Programs made at random (random_programs.hpp) through the interpreter and through their translations, from the same registers and memory: the same registers, flags, memory, packets in the same order and at the same
// moment, cycles, and place to go on. Then with a limit that some of them exceed: both stop at the same instruction.
//
// They are translated twice. vu_random is what a port would have. vu_random_tight has one state for each place, so that most programs leave their translation somewhere and are finished by run_on.
#include "random_programs.hpp"
#include "side_by_side.hpp"
#include "vu_random.h"
#include "vu_random_tight.h"

#include <algorithm>

using namespace vu_test;

namespace {

void compare(std::span<const VectorUnit::Native> natives) {
    SideBySide zero(0, natives), one(1, natives);
    uint64_t cycles = 0, packets = 0;
    unsigned stopped = 0, waits = 0;
    for (uint32_t seed = 1; seed <= kRandomPrograms && nue_test::failures() < 20; ++seed) {
        const unsigned unit = random_unit(seed);
        SideBySide& s = unit ? one : zero;
        RandomProgram random(seed, unit);
        std::fill(s.code().begin(), s.code().end(), uint8_t(0));
        s.changed(0, uint32_t(s.code().size()));
        s.load(random.program(), random.at());
        for (uint32_t round = 0; round < 12; ++round) {
            Dice d(seed * 1000 + round);
            random_registers(d, s.registers);
            random_registers(d, s.unit1);
            s.data.resize(unit ? 0x4000 : 0x1000);
            random_data(d, s.data);
            s.top = d.next();
            s.itop = d.next();
            const std::string what = "program " + std::to_string(seed) + ", round " + std::to_string(round);
            const Run plain = s.interpreted(random.at(), 1u << 20), fast = s.translated(random.at(), 1u << 20);
            CHECK(plain.ended);
            EXPECT_SAME(plain, fast, what);
            cycles += plain.cycles;
            packets += plain.sent.size();
            for (const uint32_t limit : {1 + d.below(plain.cycles + 1), 1 + d.below(8)}) {
                if (round) break;                                // each of these writes to the log
                const Run plain_short = s.interpreted(random.at(), limit), fast_short = s.translated(random.at(), limit);
                EXPECT_SAME(plain_short, fast_short, what + ", limit " + std::to_string(limit));
                stopped += !plain_short.ended;
            }
            waits += plain.sent.size() > 1;
        }
    }
    CHECK_EQ(zero.without_translation + one.without_translation, 0u);
    CHECK(packets > 1000 && stopped > kRandomPrograms && waits > 100);      // the programs do what they are there for
    std::printf("  %llu cycles, %llu packets, %u runs over their limit\n", static_cast<unsigned long long>(cycles), static_cast<unsigned long long>(packets), stopped);
}

}  // namespace

TEST_CASE(random_programs) { compare(vu_random_programs); }
TEST_CASE(random_programs_that_leave_their_translation) { compare(vu_random_tight_programs); }

TEST_MAIN_BEGIN
RUN(random_programs);
RUN(random_programs_that_leave_their_translation);
TEST_MAIN_END
