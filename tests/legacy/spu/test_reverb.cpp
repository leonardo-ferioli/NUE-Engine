// The reverb unit: echoes at the distances that the registers say, on both sides; a whole room against the formula written a second time; one turn by hand; what it reads and writes, in which order and where its
// addresses go; silence, and the switch that keeps it from writing.
#include <cstdint>
#include <vector>

#include "nue_legacy/spu/reverb.hpp"
#include "nue_test.h"
#include "spu_memory.hpp"
#include "spu_room.hpp"

using namespace nue::legacy::spu;
using namespace spu_test;

namespace {

uint32_t next_random(uint32_t* state) { return (*state = *state * 1664525u + 1013904223u) >> 8; }

struct Heard { std::vector<int32_t> side[2]; };

// `samples` output samples of silence but for one: `loud` on one side at `when`.
Heard hear_one(Reverb& reverb, Memory& memory, int side, uint32_t when, int16_t loud, uint32_t samples) {
    Heard heard;
    for (uint32_t now = 0; now < samples; ++now) {
        const int16_t in = now == when ? loud : int16_t(0);
        int32_t left = 1, right = 1;
        reverb.step(memory, true, side == 0 ? in : int16_t(0), side == 1 ? in : int16_t(0), &left, &right);
        heard.side[0].push_back(left);
        heard.side[1].push_back(right);
        memory.log.clear();
    }
    return heard;
}

}  // namespace

// 19 samples in each of the two filters, and two output samples for each slow one of the distance.
TEST_CASE(an_echo_comes_at_the_distance_of_its_registers) {
    static constexpr struct { int left, right, first, second; } kRooms[] = {{1000, 700, 37, 53}, {1, 2500, 1, 1}, {333, 333, 400, 5}};
    for (const auto& r : kRooms) {
        const uint32_t distance[2] = {38u + 2u * uint32_t(r.left + r.first + r.second), 38u + 2u * uint32_t(r.right + r.first + r.second)};
        for (int side = 0; side < 2; ++side) {
            // The sample falls between two turns of its side, so only the middle of the first filter, a half, carries it: what is heard is the second filter's shape, 0x4000 in its middle.
            const uint32_t when = 101 + uint32_t(side);
            Reverb reverb;
            Memory memory(0x80000);
            reverb.set_area(0x80000 - kRoomSize, 0x80000);
            echo(r.left, r.right, r.first, r.second).apply(reverb);
            const Heard heard = hear_one(reverb, memory, side, when, 0x6000, 7000);
            const std::vector<int32_t>& sound = heard.side[side];
            uint32_t loudest = 0;
            for (uint32_t now = 0; now < 7000; ++now) {
                if (sound[now] > sound[loudest]) loudest = now;
                if (now < when + distance[side] - 19 || now > when + distance[side] + 19) CHECK_EQ(sound[now], 0);
                CHECK_EQ(heard.side[1 - side][now], 0);                               // nothing crosses over
            }
            CHECK_EQ(loudest, when + distance[side]);
            CHECK_NEAR(sound[loudest], 0x3000, 4);
            CHECK_NEAR(sound[loudest - 1], 0x3000 * 10246 / 16384, 4);                // the number next to the middle
            CHECK_NEAR(sound[loudest + 3], -0x3000 * 2960 / 16384, 4);
            CHECK_EQ(sound[loudest + 2], 0);
        }
    }
}

// The two filters in a row pass a steady sound whole, and nothing at half the output rate.
TEST_CASE(the_filters_keep_low_sounds) {
    for (int kind = 0; kind < 2; ++kind) {
        Reverb reverb;
        Memory memory(0x80000);
        reverb.set_area(0x80000 - kRoomSize, 0x80000);
        echo(10, 10, 1, 1).apply(reverb);
        int32_t left = 0, right = 0;
        for (int now = 0; now < 400; ++now) {
            const int16_t in = kind == 0 || now % 2 == 0 ? int16_t(0x5000) : int16_t(-0x5000);
            reverb.step(memory, true, in, in, &left, &right);
            if (now < 200) continue;
            const int wanted = kind == 0 ? 0x5000 : 0;                                // to a unit or two for each cut and for each volume that is 0x7FFF and not one
            CHECK_NEAR(left, wanted, 24);
            CHECK_NEAR(right, wanted, 24);
        }
    }
}

TEST_CASE(a_room_is_the_same_as_its_formula) {
    const Room room = small_room();
    Reverb reverb;
    Memory memory(0x20000);
    reverb.set_area(0x1E000, 0x20000);                                                // 0x2000 bytes: the unit goes round every 8192 samples
    room.apply(reverb);
    SecondReverb second(room, 15000 + 0x1000);
    uint32_t random = 99;
    int different = 0, loud = 0;
    for (uint32_t now = 0; now < 30000; ++now) {
        // Loud noise, so loud that sums are clipped; then a quiet one, then the tail alone.
        int left = int(int16_t(uint16_t(next_random(&random)))), right = int(int16_t(uint16_t(next_random(&random))));
        if (now > 8000) { left /= 64; right /= 64; }
        if (now > 16000) left = right = 0;
        int32_t out_left = 0, out_right = 0;
        int wanted_left = 0, wanted_right = 0;
        reverb.step(memory, true, int16_t(left), int16_t(right), &out_left, &out_right);
        memory.log.clear();
        second.step(left, right, &wanted_left, &wanted_right);
        different += out_left != wanted_left || out_right != wanted_right;
        loud += out_left > 0x2000 || out_right > 0x2000;
    }
    CHECK_EQ(different, 0);
    CHECK(loud > 500);
}

// One turn of the left side, all numbers worked out on paper. What comes in is silence.
TEST_CASE(one_turn_by_hand) {
    for (int lowest = 0; lowest < 3; ++lowest) {
        Memory memory(0x10000);
        Reverb reverb;
        reverb.set_area(0x1000, 0x3000);
        const auto cell = [&](Register which, int32_t offset, int16_t value) {
            reverb.set(which, offset);
            memory.poke(uint32_t(0x1000 + offset), value);
        };
        reverb.set(Register::vWALL, 0x4000);
        reverb.set(Register::vIIR, lowest == 0 ? 0x6000 : -0x8000);
        reverb.set(Register::vCOMB1, 0x4000);
        reverb.set(Register::vCOMB2, 0x2000);
        reverb.set(Register::vCOMB3, -0x2000);
        reverb.set(Register::vCOMB4, -0x8000);
        reverb.set(Register::vAPF1, 0x4000);
        reverb.set(Register::vAPF2, -0x8000);
        reverb.set(Register::dAPF1, 0x40);
        reverb.set(Register::dAPF2, 0x80);
        cell(Register::dLSAME, 0x100, 1001);
        cell(Register::dRDIFF, 0x200, -3);
        reverb.set(Register::mLSAME, 0x300);
        memory.poke(0x1000 + 0x2FE, lowest == 2 ? -32768 : -2000);
        reverb.set(Register::mLDIFF, 0x400);
        memory.poke(0x1000 + 0x3FE, 3001);
        cell(Register::mLCOMB1, 0x500, 601);
        cell(Register::mLCOMB2, 0x600, -601);
        cell(Register::mLCOMB3, 0x700, 5);
        cell(Register::mLCOMB4, 0x800, 7);
        reverb.set(Register::mLAPF1, 0x900);
        memory.poke(0x1000 + 0x8C0, 100);
        reverb.set(Register::mLAPF2, 0xA00);
        memory.poke(0x1000 + 0x980, 11);
        int32_t left = 0, right = 0;
        reverb.step(memory, true, 0, 0, &left, &right);
        // The wall: 1001 / 2, down: 500. Of the other side -3 / 2: -2.
        // At 0.75: 500 * 1.5 = 750; -2000 * 0.5 = -1000 (0.25, one bit more); half of -250. And -2 * 1.5 = -3; 3001 * 0.5 = 1500; half of 1497, down.
        // At the lowest volume what comes in counts -1, and what was there -2 instead of 2: 500 * -2 = -1000, -2000 * -4 = 8000, half of 7000. A lowest cell counts nothing: -500. And -2 * -2 = 4, 3001 * -4 = -12004.
        static constexpr int kSame[3] = {-125, 3500, -500}, kDifferent[3] = {748, -6000, -6000};
        CHECK_EQ(memory.peek(0x1300), kSame[lowest]);
        CHECK_EQ(memory.peek(0x1400), kDifferent[lowest]);
        // The taps: 601 * 1 = 601; -601 * 0.5 = -300.5: -301; 5 * -0.5 = -2.5: -3; 7 * -2 = -14: 283. The first filter: 100 * -1: 183, half of it 91.
        CHECK_EQ(memory.peek(0x1900), 91);
        // Out of it: 91 * 1 + 2 * 100 = 291; the second one with the other sign of the lowest volume, which is 0x7FFF: 11 * 1.99994 = 21.999: 21; 312 / 2.
        CHECK_EQ(memory.peek(0x1A00), 156);
        // Out of that: 156 * -2 + 2 * 11 = -290, half of it -145, which the filter gives with a weight of -1 of 0x2000: -145 * -1 / 8192, down, is 0.
        CHECK_EQ(left, 0);
        CHECK_EQ(right, 0);
        // Nine turns later it is in the middle of that filter, which passes it whole on the sample of the other side.
        for (int now = 1; now <= 19; ++now) reverb.step(memory, false, 0, 0, &left, &right);
        CHECK_EQ(left, -145);
    }
}

TEST_CASE(accesses_come_in_the_order_of_the_chip) {
    using R = Register;
    static constexpr R kOffsets[] = {R::mLSAME, R::mRSAME, R::mLCOMB1, R::mRCOMB1, R::mLCOMB2, R::mRCOMB2, R::dLSAME, R::dRSAME, R::mLDIFF, R::mRDIFF, R::mLCOMB3, R::mRCOMB3,
                                     R::mLCOMB4, R::mRCOMB4, R::dLDIFF, R::dRDIFF, R::mLAPF1, R::mRAPF1, R::mLAPF2, R::mRAPF2};
    Room room;
    int32_t next = 0x100;
    for (R which : kOffsets) room[which] = next += 0x20;
    room[R::dAPF1] = 8;
    room[R::dAPF2] = 16;
    for (bool writes : {true, false}) {
        Reverb reverb;
        Memory memory(0x10000);
        reverb.set_area(0x4000, 0x5000);
        room.apply(reverb);
        for (uint32_t turn = 0; turn < 4; ++turn) {
            const uint32_t side = turn % 2, base = 0x4000 + turn / 2 * 2;              // both sides at one place, then two bytes on
            const auto at = [&](R left) { return base + uint32_t(room.values[unsigned(left) + side]); };
            const uint32_t other = base + uint32_t(room.values[unsigned(R::dLDIFF) + 1 - side]);
            const char w = writes ? 'w' : 'r';
            const std::vector<Access> expected = {
                {'r', at(R::dLSAME)}, {'r', at(R::mLSAME) - 2}, {'r', other}, {w, at(R::mLSAME)}, {'r', at(R::mLDIFF) - 2}, {'r', at(R::mLCOMB1)}, {w, at(R::mLDIFF)},
                {'r', at(R::mLCOMB2)}, {'r', at(R::mLCOMB3)}, {'r', at(R::mLCOMB4)}, {'r', at(R::mLAPF1) - 8}, {'r', at(R::mLAPF2) - 16}, {w, at(R::mLAPF1)}, {w, at(R::mLAPF2)}};
            memory.log.clear();
            int32_t left, right;
            reverb.step(memory, writes, 0, 0, &left, &right);
            CHECK(memory.log == expected);
        }
    }
}

// The area wraps at its end. An offset is a number without a sign to the chip: a negative one is past the end, so it lands one size of the area lower than meant.
TEST_CASE(addresses_wrap_once) {
    Memory memory(0x10000);
    Reverb reverb;
    reverb.set_area(0x4000, 0x4020);                   // sixteen cells
    reverb.set(Register::dLSAME, 0x18);
    reverb.set(Register::mLCOMB1, 0x28);               // more than the area
    std::vector<uint32_t> near_end, before, beyond;
    for (int pair = 0; pair < 17; ++pair) {
        int32_t left, right;
        memory.log.clear();
        reverb.step(memory, true, 0, 0, &left, &right);
        near_end.push_back(memory.log[0].address);
        before.push_back(memory.log[1].address);       // mLSAME is 0: the cell before it
        beyond.push_back(memory.log[5].address);
        reverb.step(memory, true, 0, 0, &left, &right);
    }
    for (uint32_t pair = 0; pair < 17; ++pair) {
        const uint32_t place = 0x4000 + pair % 16 * 2;
        CHECK_EQ(near_end[pair], place + 0x18 < 0x4020 ? place + 0x18 : place + 0x18 - 0x20);
        CHECK_EQ(before[pair], place - 2 - 0x20);
        CHECK_EQ(beyond[pair], place + 0x28 - 0x20);
    }
    // The register of the area starts the unit at the beginning again, whatever is written.
    reverb.set_area(0x4000, 0x4020);
    memory.log.clear();
    int32_t left, right;
    reverb.step(memory, true, 0, 0, &left, &right);
    CHECK_EQ(memory.log[0].address, 0x4018u);
}

TEST_CASE(silence_stays_silence) {
    Reverb reverb;
    Memory memory(0x20000);
    reverb.set_area(0x1E000, 0x20000);
    small_room().apply(reverb);
    int loud = 0;
    for (int now = 0; now < 20000; ++now) {
        int32_t left = 1, right = 1;
        reverb.step(memory, true, 0, 0, &left, &right);
        memory.log.clear();
        loud += left != 0 || right != 0;
    }
    CHECK_EQ(loud, 0);
    for (uint8_t byte : memory.bytes) loud += byte != 0;
    CHECK_EQ(loud, 0);

    // Without an area nothing is touched and nothing is heard, however loud it is.
    Reverb none;
    small_room().apply(none);
    for (int now = 0; now < 200; ++now) {
        int32_t left = 1, right = 1;
        none.step(memory, true, 0x7000, 0x7000, &left, &right);
        loud += left != 0 || right != 0;
    }
    CHECK_EQ(loud, 0);
    CHECK(memory.log.empty());
}

// With the switch off the unit goes on reading, and what lies in the area is heard; nothing is changed.
TEST_CASE(without_writes_memory_stays_as_it_is) {
    Reverb reverb;
    Memory memory(0x20000);
    uint32_t random = 3;
    for (uint8_t& byte : memory.bytes) byte = uint8_t(next_random(&random));
    const std::vector<uint8_t> before = memory.bytes;
    reverb.set_area(0x1E000, 0x20000);
    small_room().apply(reverb);
    int loud = 0;
    for (int now = 0; now < 20000; ++now) {
        int32_t left = 0, right = 0;
        reverb.step(memory, false, 0x7000, -0x7000, &left, &right);
        loud += left != 0 && right != 0;
    }
    CHECK(memory.bytes == before);
    CHECK(loud > 10000);
    int written = 0;
    for (const Access& access : memory.log) written += access.kind == 'w';
    CHECK_EQ(written, 0);
    CHECK_EQ(memory.log.size(), size_t(20000 * 14));
}

TEST_MAIN_BEGIN
    RUN(an_echo_comes_at_the_distance_of_its_registers);
    RUN(the_filters_keep_low_sounds);
    RUN(a_room_is_the_same_as_its_formula);
    RUN(one_turn_by_hand);
    RUN(accesses_come_in_the_order_of_the_chip);
    RUN(addresses_wrap_once);
    RUN(silence_stays_silence);
    RUN(without_writes_memory_stays_as_it_is);
TEST_MAIN_END
