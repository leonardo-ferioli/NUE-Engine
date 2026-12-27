// What Andrew Church's test of the 750CL expects of quantised loads and stores (ppc750cl.s, "No copyright is claimed on this file"; it ran without a failure on a Wii U).
#include "quantized/harness.hpp"

namespace nue::legacy::ppc::test {
namespace {
constexpr uint32_t kAt = 0x200;
constexpr uint64_t kOne = 0x3FF0000000000000, kTwo = 0x4000000000000000;

struct Trip { uint32_t gqr, raw; uint64_t first, second; };             // the same type and scale for the load and for the store, which gives the bytes back
const Trip kTrips[] = {
    {0x00040004, 0x01FE, kOne, 0x406FC00000000000},                     // 1, 254
    {0x02040204, 0x04F8, kOne, 0x404F000000000000},                     // 62
    {0x3F043F04, 0x01FE, kTwo, 0x407FC00000000000},                     // 508
    {0x00050005, 0x0123FEDC, 0x4072300000000000, 0x40EFDB8000000000},   // 291, 65244
    {0x02050205, 0x0123FEDC, 0x4052300000000000, 0x40CFDB8000000000},
    {0x3F053F05, 0x0123FEDC, 0x4082300000000000, 0x40FFDB8000000000},
    {0x00060006, 0x01FE, kOne, kTwo | kSign},                           // 1, -2
    {0x02060206, 0x04F8, kOne, kTwo | kSign},
    {0x3F063F06, 0x01FE, kTwo, 0xC010000000000000},
    {0x00070007, 0x0123FEDC, 0x4072300000000000, 0xC072400000000000},   // 291, -292
    {0x02070207, 0x0123FEDC, 0x4052300000000000, 0xC052400000000000},
    {0x3F073F07, 0x0123FEDC, 0x4082300000000000, 0xC082400000000000}};

struct Stored { uint32_t gqr; uint64_t first, second; uint32_t raw; };
const Stored kStored[] = {
    {4, 0x4002000000000000, 0x400E000000000000, 0x0203},                // 2.25 and 3.75: cut
    {5, 0x4002000000000000, 0x400E000000000000, 0x00020003},
    {6, 0x4002000000000000, 0x400E000000000000, 0x0203},
    {6, 0xC002000000000000, 0xC00E000000000000, 0xFEFD},
    {7, 0x4002000000000000, 0x400E000000000000, 0x00020003},
    {7, 0xC002000000000000, 0xC00E000000000000, 0xFFFEFFFD},
    {4, kInfinity, kInfinity | kSign, 0xFF00},                          // too much
    {5, kInfinity, kInfinity | kSign, 0xFFFF0000},
    {6, kInfinity, kInfinity | kSign, 0x7F80},
    {7, kInfinity, kInfinity | kSign, 0x7FFF8000},
    {4, 0x7FFA000000000000, 0xFFF4000000000000, 0xFF00},                // NaNs, by their sign
    {5, 0x7FFA000000000000, 0xFFF4000000000000, 0xFFFF0000},
    {6, 0x7FFA000000000000, 0xFFF4000000000000, 0x7F80},
    {7, 0x7FFA000000000000, 0xFFF4000000000000, 0x7FFF8000}};
}  // namespace

void known_results() {
    Machine& m = machine();
    rest_mode();
    m.ctx.r4.u64 = kAt;
    for (const Trip& t : kTrips) {
        const uint32_t bytes = 2 * value_bytes(t.gqr & 7);
        m.ctx.gqr[1] = t.gqr;
        m.put(kAt, bytes, t.raw);
        m.call("load 1 0");
        CHECK_EQ(m.ctx.f3.u64, t.first);
        CHECK_EQ(m.ctx.f3.ps1_u64, t.second);
        m.put(kAt, 4, 0);
        m.call("store 1 0");
        CHECK_EQ(m.get(kAt, bytes), t.raw);
    }
    for (const Stored& s : kStored) {
        m.ctx.gqr[1] = s.gqr;
        m.set_pair(3, s.first, s.second);
        m.call("store 1 0");
        CHECK_EQ(m.get(kAt, 2 * value_bytes(s.gqr)), s.raw);
    }

    // Floats. A load changes no bit; a store makes a denormal number 0, keeps the sign of a zero, and cuts what is no single, the exponent too.
    m.ctx.gqr[0] = 0;
    m.put(kAt, 4, 0x7FD00000);
    m.put(kAt + 4, 4, 0xFFA00000);
    m.call("load 0 0");
    m.call("store 0 0");
    CHECK_EQ(m.get(kAt, 4), 0x7FD00000u);
    CHECK_EQ(m.get(kAt + 4, 4), 0xFFA00000u);
    m.ctx.r4.u64 = kAt + 4;
    m.call("load 0 1");
    CHECK_EQ(m.ctx.f3.u64, 0xFFF4000000000000ull);
    CHECK_EQ(m.ctx.f3.ps1_u64, kOne);
    m.ctx.r4.u64 = kAt;
    m.put(kAt, 4, 1);
    m.put(kAt + 4, 4, 2);
    m.call("load 0 0");
    CHECK_EQ(m.ctx.f3.u64, 0x36A0000000000000ull);
    CHECK_EQ(m.ctx.f3.ps1_u64, 0x36B0000000000000ull);
    m.call("store 0 0");
    CHECK_EQ(m.get(kAt, 4), 0u);
    CHECK_EQ(m.get(kAt + 4, 4), 0u);
    m.set_pair(3, kSign, kSign);
    m.call("store 0 0");
    CHECK_EQ(m.get(kAt, 4), 0x80000000u);
    CHECK_EQ(m.get(kAt + 4, 4), 0x80000000u);
    m.set_pair(3, 0x3FF5555555555555, 0);
    m.call("store 0 1");
    CHECK_EQ(m.get(kAt, 4), 0x3FAAAAAAu);
    m.set_pair(3, 0x50123456789ABCDE, 0);
    m.call("store 0 1");
    CHECK_EQ(m.get(kAt, 4), 0x4091A2B3u);
}

}  // namespace nue::legacy::ppc::test
