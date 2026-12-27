// The host's floating-point mode around a guest that rounds towards zero and flushes small numbers, as programs of the Nintendo 3DS do.
#include "nue_legacy/arm/a32/run.hpp"
#include "nue_test.h"

#include <cstdint>
#include <cstring>

using namespace nue::legacy::arm;

namespace {
uint32_t third() {                              // 1 / 3: 0x3EAAAAAB to the nearest, 0x3EAAAAAA towards zero
    volatile float one = 1, three = 3;
    volatile float result = one / three;
    const float r = result;
    uint32_t bits;
    std::memcpy(&bits, &r, sizeof bits);
    return bits;
}
bool keeps_small_numbers() {
    volatile float smallest = 0x1p-126f, half = 0.5f;
    volatile float result = smallest * half;
    const float r = result;
    uint32_t bits;
    std::memcpy(&bits, &r, sizeof bits);        // a comparison would flush it once more
    return bits != 0;
}
uint32_t g_guest, g_host, g_again, g_changed;
bool g_guest_small, g_host_small, g_changed_small;

void guest(A32Context& c, uint8_t*) {
    g_guest = third();
    g_guest_small = keeps_small_numbers();
    {
        const A32HostMode mode(c);              // as in an answer to a system call
        g_host = third();
        g_host_small = keeps_small_numbers();
    }
    g_again = third();
    a32_set_fpscr(c, 0x01800000);               // down, flush to zero
    a32_set_fpscr(c, 0);
    g_changed = third();
    g_changed_small = keeps_small_numbers();
    a32_set_fpscr(c, 0x03C00000);
    c.r[15] = c.r[14];
}
}  // namespace

TEST_CASE(guest_and_host) {
    A32Code code;
    code.set(0x100, &guest);
    A32Core core;
    core.c.code = &code;
    core.c.r[14] = kA32HostKey;
    core.c.fpscr = 0x03C00000;                  // default NaN, flush to zero, towards zero
    CHECK(a32_run(core.c, nullptr, 0x100, kA32HostKey));
    CHECK_EQ(g_guest, 0x3EAAAAAAu);
    CHECK(!g_guest_small);
    CHECK_EQ(g_host, 0x3EAAAAABu);
    CHECK(g_host_small);
    CHECK_EQ(g_again, 0x3EAAAAAAu);
    CHECK_EQ(g_changed, 0x3EAAAAABu);
    CHECK(g_changed_small);
    CHECK_EQ(third(), 0x3EAAAAABu);
    CHECK(keeps_small_numbers());
}

TEST_MAIN_BEGIN
RUN(guest_and_host);
TEST_MAIN_END
