#include "run.hpp"

namespace integer_test {

void run_atomic(Run& r) {
    X86Context& c = r.ctx();
    // Memory, memory without alignment, its second view, and a register of a chip: the same answers.
    for (const uint32_t place : {kData, kData + 0x21, 0xF0000000 + kData + 0x40, 0xF0000000 + kData + 0x62, 0xFD000010u}) {
        const auto get = [&] { return place >= 0xFD000000 ? r.machine.hardware[4] : r.guest.get(place & 0x0FFFFFFF); };
        const auto put = [&](uint32_t v) { if (place >= 0xFD000000) r.machine.hardware[4] = v; else r.guest.put(place & 0x0FFFFFFF, v); };
        put(40);
        CHECK_EQ(r.call("exchange_add", {place, 0xFFFFFFFE}), 40u);
        CHECK_EQ(get(), 38u);
        CHECK_EQ(r.call("exchange", {place, 7}), 38u);
        CHECK_EQ(get(), 7u);
        CHECK_EQ(r.call("compare_exchange", {place, 8, 6}), 7u);
        CHECK(get() == 7 && c.ecx.u32 == 0);
        CHECK_EQ(r.call("compare_exchange", {place, 8, 7}), 7u);
        CHECK(get() == 8 && c.ecx.u32 == 1);
        CHECK_EQ(r.call("plain_compare_exchange", {place, 9, 8}), 8u);
        CHECK_EQ(get(), 9u);
        CHECK_EQ(r.call("plain_compare_exchange", {place, 10, 8}), 9u);
        CHECK_EQ(get(), 9u);
        put(0);
        CHECK_EQ(r.call("spin_lock", {place}), 3u);
        CHECK_EQ(get(), 1u);
        CHECK_EQ(r.call("spin_lock", {place}), 0u);
    }
    r.guest.put(kData, 0x11223344);
    CHECK_EQ(r.call("exchange_byte", {kData + 1, 0xAABBCCDD}), 0xAABB33DDu);
    CHECK_EQ(r.guest.get(kData), 0x1122CC44u);

    for (const uint32_t place : {kData + 8, kData + 0x14, 0xF0000000 + kData + 0x30}) {
        const uint32_t at = place & 0x0FFFFFFF;
        r.guest.put(at, 1);
        r.guest.put(at + 4, 2);
        CHECK_EQ(r.call("exchange8", {place, 1, 3, 5, 6}), 1u);
        CHECK(c.ecx.u32 == 0 && c.edx.u32 == 2 && r.guest.get(at) == 1 && r.guest.get(at + 4) == 2);
        CHECK_EQ(r.call("exchange8", {place, 1, 2, 5, 6}), 1u);
        CHECK(c.ecx.u32 == 1 && c.edx.u32 == 2 && r.guest.get(at) == 5 && r.guest.get(at + 4) == 6);
    }

    r.guest.put(kData, 0x0001FFFF);
    r.guest.put(kData + 4, 0x70FF1234);
    r.guest.put(kData + 8, 1000);
    uint32_t first = 0x0001FFFF + 0x105, second = 0x70FF1234, third = 1000;
    first = (first & 0xFFFF) | ((first >> 16) + 0x1234) << 16;
    second = ((second | 0x81) & 0xFFFFFFFE) ^ 0x0500;
    second += 1;
    third = third - 0x105 - 0x106 + 1;
    third = (third & 0xFFFFFF00) | ((third - 1) & 0xFF);
    third = ~(0 - third);
    const uint32_t before = third >> 31;
    third = ((third | 2) & ~1u) ^ 0x80000000;
    CHECK_EQ(r.call("locked_games", {kData}), before);
    CHECK_EQ(r.guest.get(kData), first);
    CHECK_EQ(r.guest.get(kData + 4), second);
    CHECK_EQ(r.guest.get(kData + 8), third);

    CHECK_EQ(r.call("xadd_registers", {30, 12}), 42u);
    CHECK_EQ(c.edx.u32, 30u);
    CHECK_EQ(r.call("xadd_itself", {21}), 42u);
}

}  // namespace integer_test
