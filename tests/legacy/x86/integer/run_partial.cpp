#include "run.hpp"

namespace integer_test {

void run_partial(Run& r) {
    for (const uint32_t v : kCorners) {
        const uint32_t al = v & 0xFF, doubled = al * 2 & 0xFF;
        CHECK_EQ(r.call("mix", {v}), (v & 0xFFFF0000) | doubled << 8 | al);
        const uint32_t byte = al & 0x80 ? al | 0xFFFFFF00 : al;
        CHECK_EQ(r.call("extend", {v}), byte);
        CHECK_EQ(r.ctx().edx.u32, 0x77770000u | (byte >> 31 ? 0xFFFFu : 0u));
        CHECK_EQ(r.call("extend_cdq", {v}), v >> 31 ? 0xFFFFFFFFu : 0u);
        for (const uint32_t w : kCorners) {
            CHECK_EQ(r.call("sixteen", {v, w}), v + w);
            CHECK_EQ(r.call("lea_forms", {v, w}), (v & 0xFFFF0000) | ((v + w) & 0xFFFF));
            CHECK_EQ(r.ctx().edx.u32, v + w * 4 - 8);
            CHECK_EQ(r.ctx().ecx.u32, (w + 3 + 0x10) & 0xFFFF);
        }
    }
    CHECK_EQ(r.call("swap", {0x11223344, 0xCAFE}), 0xCAFEu);
    CHECK_EQ(r.ctx().edx.u32, 0x44332211u);
    for (uint32_t n = 0; n < 256; ++n) *r.memory(kData + n) = uint8_t(255 - n);
    CHECK_EQ(r.call("translate", {kData, 0xABCDEF03}), 0xABCDEFFCu);
    CHECK_EQ(r.call("translate", {kData, 0xFF}), 0u);               // al without its sign
    std::memset(r.memory(kData), 0, 8);
    r.call("store_pieces", {kData, 0x11223344});
    CHECK_EQ(r.guest.get(kData), 0x33449933u);
    CHECK_EQ(r.guest.get(kData + 4), 0x0000ABCDu);
    CHECK_EQ(r.call("selectors", {0x12340010, 0}), 0x12340010u);
    CHECK(r.ctx().seg[3] == 0x10 && r.ctx().seg[4] == 0x10 && r.ctx().ecx.u32 == 0x10);
    CHECK(r.ctx().edx.u32 == 0x12340010 && r.ctx().seg[0] == 0x28);
}

}  // namespace integer_test
