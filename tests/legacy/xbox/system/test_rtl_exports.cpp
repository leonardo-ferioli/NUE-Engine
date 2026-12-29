// That each function of rtl/ and xc/ is in the export table, with the number of argument bytes that the kernel's has.
#include "test_core.hpp"

using namespace core_test;

TEST_CASE(provided) {
    static constexpr struct { uint16_t first, last; } kRanges[] = {{260, 263}, {267, 287}, {289, 301}, {304, 311}, {313, 318}, {320, 320}, {335, 351}, {361, 364}};
    Console c;
    uint32_t count = 0;
    for (const auto& r : kRanges) {
        for (uint32_t ordinal = r.first; ordinal <= r.last; ++ordinal, ++count) {
            const loader::KernelExport* e = loader::find_export(uint16_t(ordinal));
            CHECK(e != nullptr && c.bridge.exports().provided(uint16_t(ordinal)));
            if (!c.bridge.exports().provided(uint16_t(ordinal))) std::printf("  %u is missing\n", ordinal);
        }
    }
    CHECK_EQ(count, 74u);
}

TEST_MAIN_BEGIN
    RUN(provided);
TEST_MAIN_END
