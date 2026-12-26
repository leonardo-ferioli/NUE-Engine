// param.sfo: a file written here, and the same one damaged in many ways.
#include "nue_test.h"

#include "nue_legacy/ps4/loader/param_sfo.hpp"

#include <vector>

using namespace nue::legacy::ps4::loader;

static std::vector<uint8_t> file() {
    std::vector<uint8_t> f;
    const auto u32 = [&](uint32_t v) { for (int i = 0; i < 4; ++i) f.push_back(uint8_t(v >> (8 * i))); };
    const auto u16 = [&](uint16_t v) { f.push_back(uint8_t(v)); f.push_back(uint8_t(v >> 8)); };
    const auto text = [&](const char* s, size_t room) { const size_t n = std::strlen(s); for (size_t i = 0; i < room; ++i) f.push_back(i < n ? uint8_t(s[i]) : 0); };
    u32(0x46535000); u32(0x101); u32(20 + 2 * 16); u32(20 + 2 * 16 + 32); u32(2);
    u16(0); u16(0x0204); u32(10); u32(16); u32(0);                       // TITLE_ID
    u16(9); u16(0x0404); u32(4); u32(4); u32(16);                        // USER_DEFINED_PARAM_1
    text("TITLE_ID", 9); text("USER_DEFINED_PARAM_1", 23);
    text("CUSA00000", 16); u32(1234);
    return f;
}

TEST_CASE(reads) {
    ParamSfo sfo;
    std::string error;
    const auto f = file();
    CHECK(parse_param_sfo(f, sfo, error));
    CHECK(sfo.text("TITLE_ID") == "CUSA00000");
    CHECK_EQ(sfo.number("USER_DEFINED_PARAM_1"), 1234);
    CHECK_EQ(sfo.number("USER_DEFINED_PARAM_2", 7), 7);
}
TEST_CASE(damaged) {                                   // any answer is good, as long as it comes back
    const auto good = file();
    ParamSfo sfo;
    std::string error;
    for (size_t n = 0; n < good.size(); ++n) parse_param_sfo({good.data(), n}, sfo, error);
    uint32_t seed = 1;
    for (int i = 0; i < 3000; ++i) {
        auto bad = good;
        for (int k = 0; k < 3; ++k) { seed = seed * 1664525 + 1013904223; bad[seed % bad.size()] = uint8_t(seed >> 24); }
        parse_param_sfo(bad, sfo, error);
    }
    CHECK(!parse_param_sfo({good.data(), 19}, sfo, error));
}

TEST_MAIN_BEGIN
    RUN(reads);
    RUN(damaged);
TEST_MAIN_END
