// Clocks and sleeping, called as a title does: by NID, through the table of libraries.
#include "nue_test.h"
#include "support/guest.hpp"

#include "nue_legacy/ps4/system/system.hpp"

using namespace nue::legacy::ps4;
struct Timespec { int64_t s, ns; };

TEST_CASE(clocks) {
    const uint64_t a = guest::import<uint64_t>("libkernel", "sceKernelGetProcessTime"), t0 = guest::import<uint64_t>("libkernel", "sceKernelReadTsc");
    CHECK_EQ(guest::import<int32_t>("libkernel", "sceKernelUsleep", 20'000u), 0);
    const uint64_t b = guest::import<uint64_t>("libkernel", "sceKernelGetProcessTime"), t1 = guest::import<uint64_t>("libkernel", "sceKernelReadTsc");
    CHECK(b - a >= 19'000 && b - a < 5'000'000);
    CHECK_EQ(guest::import<uint64_t>("libkernel", "sceKernelGetTscFrequency"), 1'594'000'000ull);
    CHECK_NEAR(double(t1 - t0) / 1594.0, double(b - a), 5000);
    CHECK_NEAR(double(x64_rdtsc()), double(guest::import<uint64_t>("libkernel", "sceKernelReadTsc")), 1594.0 * 5000);       // rdtsc agrees with the kernel's
    Timespec first{}, second{};
    CHECK_EQ(guest::import<int32_t>("libkernel", "sceKernelClockGettime", 4, &first), 0);
    CHECK_EQ(guest::import<int32_t>("libScePosix", "clock_gettime", 4, &second), 0);
    CHECK(second.s > first.s || (second.s == first.s && second.ns >= first.ns));
}
TEST_CASE(errors) {
    Timespec t{};
    CHECK_EQ(guest::import<int32_t>("libkernel", "sceKernelClockGettime", 99, &t), kernel_error(kEINVAL));
    CHECK_EQ(guest::import<int32_t>("libScePosix", "clock_gettime", 99, &t), -1);
    CHECK_EQ(services().get_errno(), kEINVAL);
    CHECK_EQ(uint32_t(guest::import<int32_t>("libkernel", "sceKernelNanosleep", static_cast<Timespec*>(nullptr), &t)), 0x8002000Eu);
}

TEST_MAIN_BEGIN
    add_system();
    RUN(clocks);
    RUN(errors);
TEST_MAIN_END
