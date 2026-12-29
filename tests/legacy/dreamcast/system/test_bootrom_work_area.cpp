// Low memory as programs find it: what is where, and the sum that one of them makes over it, written out here as the program does it.
#include "nue_test.h"

#include "bootrom/work_area.hpp"
#include "nue_legacy/machine/endian.hpp"

#include <vector>

using namespace nue::legacy::dreamcast::system;
using namespace nue::legacy::dreamcast::system::bootrom;
using nue::legacy::machine::load_le;

namespace {

struct Low {
    explicit Low(const Flash& flash) : bytes(kWorkAreaBytes + 16, 0x77) { write_work_area(bytes.data(), flash); }
    std::vector<uint8_t> bytes;
    uint32_t word(uint32_t at) const { return load_le<uint32_t>(bytes.data() + at); }
};

}  // namespace

TEST_CASE(what_is_where) {
    const Flash flash;
    const Low low(flash);
    const struct { uint32_t at, value; } words[] = {
        {0x00, 0x00090009}, {0x04, 0x001B0009}, {0x08, 0x0009AFFD}, {0x10, 0x00090009}, {0x14, 0x0009002B}, {0x18, 0x00090009}, {0x1C, 0x0009000B}, {0x64, 0x8C008100}, {0x90, 0xFF800000},
        {0xA0, 0}, {0xA4, 0xA0100000}, {0xA8, 0xA0200000}, {0xAC, 0xA05F7000}, {0xB0, 0x8C003C00}, {0xB4, 0x8C003D80}, {0xB8, 0x8C003D00}, {0xBC, 0x8C001000}, {0xC0, 0x8C0010F0}, {0xE0, 0x8C000800},
    };
    for (const auto& w : words) CHECK_EQ(low.word(w.at), w.value);
    CHECK_EQ(low.bytes[0x2C], 0x16);
    CHECK_EQ(low.word(0x100), 0xFFFFFFFFu);
    CHECK_EQ(low.word(kWorkAreaBytes), 0x77777777u);               // the disc's description is not touched
}

TEST_CASE(the_sum) {
    for (uint32_t id = 0; id < 3; ++id) {
        FlashSettings settings;
        settings.console_id[0] = uint8_t(id * 77);
        const Low low(Flash{settings});
        const auto half = [&](uint32_t i) { return int32_t(load_le<int16_t>(low.bytes.data() + 0x10F0 + 2 * i)); };
        int32_t sum = int32_t(0xFFF937D1);
        for (uint32_t i = 0; i < 10; ++i) sum -= half(i);
        for (uint32_t i = 247; i < 250; ++i) sum += half(i);
        for (uint32_t i = 1088; i < 1099; ++i) sum -= half(i);
        for (uint32_t i = 4162; i < 4260; ++i) sum += half(i);
        CHECK_EQ(sum, 0);
        CHECK_EQ(work_area_sum(low.bytes.data()), 0);
    }
}

TEST_CASE(it_notices_a_change) {
    const Flash flash;
    Low low(flash);
    low.bytes[0x10F0] ^= 1;
    CHECK(work_area_sum(low.bytes.data()) != 0);
}

TEST_MAIN_BEGIN
    RUN(what_is_where);
    RUN(the_sum);
    RUN(it_notices_a_change);
TEST_MAIN_END
