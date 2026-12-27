// The public headers of this module compile by themselves and say what the other modules rely on.
#include "nue_legacy/cell_spu/code.h"
#include "nue_legacy/cell_spu/host.hpp"
#include "nue_legacy/cell_spu/runtime.hpp"
#include "nue_test.h"

#include <type_traits>

using namespace nue::legacy::cell_spu;
using namespace nue::legacy;

TEST_CASE(contract) {
    static SPUContext ctx;
    alignas(128) static uint8_t ls[kLocalStore];
    for (uint32_t i = 0; i < 16; ++i) ls[0x100 + i] = uint8_t(i);
    ctx.r[3] = spu_load(ls, 0x40107);                           // wraps, and drops the low bits
    CHECK_EQ(spu_word(ctx.r[3], 0), 0x00010203u);
    CHECK_EQ(spu_word(ctx.r[3], 3), 0x0C0D0E0Fu);
    CHECK(ctx.r[3].u8[15] == 0 && ctx.r[3].u8[0] == 15);
    spu_store(ls, 0x200, ctx.r[3]);
    CHECK(std::memcmp(ls + 0x100, ls + 0x200, 16) == 0);
    spu_preferred(ctx.r[4], 7);
    CHECK(spu_word(ctx.r[4], 0) == 7 && spu_word(ctx.r[4], 1) == 0);
}

TEST_MAIN_BEGIN
RUN(contract);
TEST_MAIN_END
