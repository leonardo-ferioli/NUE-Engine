// The error of Win32 for each status: the ones that titles meet one by one, all of them as a sum. The numbers are those of the documented Windows of the console's years.
#include "test_core.hpp"

using namespace core_test;

TEST_CASE(of_the_files_and_waits) {
    struct Case { uint32_t status, error; };
    static constexpr Case kCases[] = {
        {0, 0}, {0x00000102, 1460}, {0x00000103, 997}, {0x00000105, 234}, {0x40000002, 87}, {0x80000005, 234}, {0x80000006, 18}, {0x8000000F, 21}, {0x8000001A, 259},
        {0xC0000001, 31}, {0xC0000002, 1}, {0xC0000003, 87}, {0xC0000004, 24}, {0xC0000005, 998}, {0xC0000008, 6}, {0xC000000D, 87}, {0xC000000E, 2}, {0xC000000F, 2}, {0xC0000010, 1},
        {0xC0000011, 38}, {0xC0000013, 21}, {0xC0000017, 8}, {0xC0000022, 5}, {0xC0000023, 122}, {0xC0000024, 6}, {0xC0000033, 123}, {0xC0000034, 2}, {0xC0000035, 183}, {0xC000003A, 3},
        {0xC000003B, 161}, {0xC0000043, 32}, {0xC0000046, 288}, {0xC0000047, 298}, {0xC0000054, 33}, {0xC000007F, 112}, {0xC000009A, 1450}, {0xC00000A2, 19}, {0xC00000BA, 5}, {0xC0000101, 145},
        {0xC0000103, 267}, {0xC0000120, 995}, {0xC0000121, 5}, {0xC0000185, 1117}, {0xC000014F, 1005}, {0xC0000102, 1392}, {0xC0020017, 1722}, {0xC0030001, 1772},
        // a fault is its own error
        {0x80000003, 0x80000003}, {0xC000001D, 0xC000001D}, {0xC0000094, 0xC0000094}, {0xC0000096, 0xC0000096}, {0xC0000095, 534},
    };
    Console c;
    for (const Case& x : kCases) {
        const uint32_t error = c.call("RtlNtStatusToDosError", {x.status});
        if (error != x.error) std::printf("  %08X\n", x.status);
        CHECK_EQ(error, x.error);
    }
    CHECK(!c.said("there is no error"));
}

TEST_CASE(dressed) {
    Console c;
    CHECK_EQ(c.call("RtlNtStatusToDosError", {0xE0000001}), 0xE0000001u);               // an application's own
    CHECK_EQ(c.call("RtlNtStatusToDosError", {0x20000001}), 0x20000001u);
    CHECK_EQ(c.call("RtlNtStatusToDosError", {0xD0000034}), 2u);
    CHECK_EQ(c.call("RtlNtStatusToDosError", {0xC0010005}), 5u);
    CHECK_EQ(c.call("RtlNtStatusToDosError", {0x80070020}), 32u);
}

TEST_CASE(without_one) {
    Console c;
    for (const uint32_t status : {0x00000001u, 0x00000104u, 0x40000004u, 0xC000000Cu, 0xC0000191u, 0xC0000389u, 0xC0990001u, 0x7FFFFFFFu & ~0x20000000u}) {
        CHECK_EQ(c.call("RtlNtStatusToDosError", {status}), 317u);
        CHECK(c.said("there is no error for " + Kernel::hex(status)));
    }
}

TEST_CASE(whole_table) {
    Console c;
    uint32_t sum = 0x811C9DC5, there = 0;
    for (const uint32_t high : {0x0000u, 0x4000u, 0x4002u, 0x8000u, 0xC000u, 0xC002u, 0xC003u}) {
        for (uint32_t low = 0; low < 0x400; ++low) {
            if (!(high | low)) continue;
            const uint32_t error = c.call("RtlNtStatusToDosError", {high << 16 | low});
            there += error != 317;
            sum = (sum ^ error) * 16777619u;
        }
    }
    CHECK_EQ(there, 732u);
    CHECK_EQ(sum, 0x7D85DF09u);
}

TEST_MAIN_BEGIN
    RUN(of_the_files_and_waits);
    RUN(dressed);
    RUN(without_one);
    RUN(whole_table);
TEST_MAIN_END
