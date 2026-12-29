// The sample decoder: numbers worked out by hand, and NUE's own decoder (nue_adpcm_psx_decode_frame), which agrees with it wherever the order of the cuts makes no difference.
#include <cstdint>
#include <initializer_list>

#include "adpcm.hpp"
#include "nue/audio_codec.h"
#include "nue_legacy/spu/voice.hpp"
#include "nue_test.h"

using namespace nue::legacy::spu;

namespace {

uint32_t next_random(uint32_t* state) { return (*state = *state * 1664525u + 1013904223u) >> 8; }

struct Four { int16_t at[4]; };
Four decode(uint8_t header, uint8_t first, uint8_t second, int older, int old) {
    const uint8_t data[2] = {first, second};
    Four four;
    decode_adpcm(header, data, int16_t(older), int16_t(old), four.at);
    return four;
}

void check(const Four& four, int a, int b, int c, int d) {
    CHECK_EQ(four.at[0], a);
    CHECK_EQ(four.at[1], b);
    CHECK_EQ(four.at[2], c);
    CHECK_EQ(four.at[3], d);
}

}  // namespace

// The low half of a byte is the earlier sample; a shift of 0 is the loudest.
TEST_CASE(shifts_without_a_filter) {
    check(decode(0x00, 0x71, 0xF8, 111, 222), 0x1000, 0x7000, -0x8000, -0x1000);
    check(decode(0x04, 0x71, 0xF8, 111, 222), 0x100, 0x700, -0x800, -0x100);
    check(decode(0x0C, 0x71, 0xF8, 111, 222), 1, 7, -8, -1);
    // Above 12 the chip leaves the sign alone, whatever the number.
    for (uint8_t header : {uint8_t(0x0D), uint8_t(0x0E), uint8_t(0x0F)}) check(decode(header, 0x71, 0xF8, 111, 222), 0, 0, -0x80, -0x80);
    // The filters that do not exist are the one that does nothing.
    for (int filter = 5; filter < 16; ++filter) check(decode(uint8_t(filter << 4), 0x71, 0xF8, 111, 222), 0x1000, 0x7000, -0x8000, -0x1000);
}

TEST_CASE(filters_by_hand) {
    // 60 / 64 of the sample before: 1000 * 60 = 60000, / 32 = 1875, / 2 = 937; 937 * 60 / 32 = 1756, 878; 878: 1646, 823; 823: 1543, 771.
    check(decode(0x10, 0x00, 0x00, 5555, 1000), 937, 878, 823, 771);
    // Rounded down, not towards zero: -1000: -1875, -938 (-937.5); -938 * 60 / 32 = -1758.75: -1759, -880; -880: -1650, -825; -825: -1546.875: -1547, -774.
    check(decode(0x10, 0x00, 0x00, 5555, -1000), -938, -880, -825, -774);
    // Two products: 2341 * 115 = 269215, / 32 = 8412.97; 1342 * -52 = -69784, / 32 = -2180.75. 8412 - 2181 = 6231, / 2 = 3115. The sum cut once would be 199431 / 64 = 3116.
    CHECK_EQ(decode(0x20, 0x00, 0x00, 1342, 2341).at[0], 3115);
    // 98 and -55: -1509 * 98 = -147882: -4622; 190 * -55 = -10450: -327; -4949 / 2: -2475. Cut once: -158332 / 64 = -2473.9: -2474.
    CHECK_EQ(decode(0x30, 0x00, 0x00, 190, -1509).at[0], -2475);
    // 122 and -60: -1693 * 122 = -206546: -6455; -2411 * -60 = 144660: 4520; -1935 / 2: -968. Cut once: -61886 / 64: -967.
    CHECK_EQ(decode(0x40, 0x00, 0x00, -2411, -1693).at[0], -968);
}

TEST_CASE(samples_are_clipped_and_the_clipped_ones_go_on) {
    // 0x7000 + 32767 * 60 / 64 is far too much; the next sample starts from the clipped one: 32767 * 60 / 32 = 61438, 30719.
    check(decode(0x10, 0x07, 0x00, 0, 32767), 32767, 30719, 28799, 26999);
    check(decode(0x10, 0x08, 0x00, 0, -32768), -32768, -30720, -28800, -27000);
}

// The core's decoder cuts the sum once. With one product or none that is the same: whole sounds come out equal. With two, a sample from the same two before it is the same or one more.
TEST_CASE(the_core_decoder_agrees_where_it_can) {
    uint32_t random = 1;
    int different = 0;
    nue_psx_state state = {0, 0, 1};
    int16_t history[2] = {0, 0};
    for (int block = 0; block < 3000; ++block) {
        uint8_t bytes[16];
        for (uint8_t& byte : bytes) byte = uint8_t(next_random(&random));
        bytes[0] = uint8_t((next_random(&random) % 2) << 4 | next_random(&random) % 13);
        int16_t expected[28];
        nue_adpcm_psx_decode_frame(&state, bytes, expected);
        for (unsigned i = 0; i < 28; i += 4) {
            int16_t four[4];
            decode_adpcm(bytes[0], bytes + 2 + i / 2, history[0], history[1], four);
            for (unsigned k = 0; k < 4; ++k) different += four[k] != expected[i + k];
            history[0] = four[2];
            history[1] = four[3];
        }
    }
    CHECK_EQ(different, 0);

    int same = 0, one_more = 0, other = 0;
    for (int round = 0; round < 20000; ++round) {
        uint8_t bytes[16] = {};
        bytes[0] = uint8_t((2 + next_random(&random) % 3) << 4 | next_random(&random) % 13);
        bytes[2] = uint8_t(next_random(&random));
        const int16_t older = int16_t(uint16_t(next_random(&random))), old = int16_t(uint16_t(next_random(&random)));
        nue_psx_state from = {old, older, 1};
        int16_t expected[28], four[4];
        nue_adpcm_psx_decode_frame(&from, bytes, expected);
        decode_adpcm(bytes[0], bytes + 2, older, old, four);
        const int difference = expected[0] - four[0];
        same += difference == 0;
        one_more += difference == 1;
        other += difference != 0 && difference != 1;
    }
    CHECK_EQ(other, 0);
    CHECK(one_more > 1000);
    CHECK(same > 10000);
}

TEST_MAIN_BEGIN
    RUN(shifts_without_a_filter);
    RUN(filters_by_hand);
    RUN(samples_are_clipped_and_the_clipped_ones_go_on);
    RUN(the_core_decoder_agrees_where_it_can);
TEST_MAIN_END
