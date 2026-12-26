// The words of generated code over the Emotion Engine's memory: they compile, and addresses fold as the console's five views do.
#define MIPS_CONTEXT ::nue::legacy::mips::R5900Context
#define MIPS_CHECKED_RETURNS
#include "nue_legacy/ps2/bridge/recomp_ee.h"
#include "nue_legacy/mips/recomp.h"

#include "nue_test.h"

using namespace nue::legacy;

// Never called: it only has to compile. Every word that the recompiler may write for this processor, over this console's memory.
[[maybe_unused]] static void words(MIPS_CONTEXT& ctx, uint8_t* base) {
    set32(ctx.r[2], MIPS_LOAD_U8(lo32(ctx.r[4]) + 1u));
    set32(ctx.r[2], uint32_t(int32_t(int16_t(MIPS_LOAD_U16(lo32(ctx.r[4]))))));
    set32(ctx.r[2], MIPS_RAM_LOAD_U32(lo32(ctx.r[29]) + 16u));
    MIPS_STORE_U8(lo32(ctx.r[4]), lo32(ctx.r[2]));
    MIPS_STORE_U16(lo32(ctx.r[4]), lo32(ctx.r[2]));
    MIPS_RAM_STORE_U32(lo32(ctx.r[29]), lo32(ctx.r[2]));
    set32(ctx.r[2], MIPS_DEVICE_LOAD(uint32_t, 0x1000u));
    MIPS_DEVICE_STORE(uint16_t, 0x1000u, lo32(ctx.r[2]));
    MIPS_SYSCALL(0x1000, 1, 0x1004)
    MIPS_BREAK(0x1000, 7, 0x1004)
    MIPS_TRAP(0x1000, 0x1004)
    MIPS_OVERFLOW(0x1000, 0x1004)
    set64(ctx.r[2], MIPS_COP0_READ(12));
    MIPS_COP0_WRITE(12, lo64(ctx.r[2]));
    MIPS_COP0(0x1000, 0x42000010, 0x1004)
    MIPS_SYNC();
    MIPS_UNIMPLEMENTED(0x1000, "something");
    MIPS_CHECKPOINT(0x1000, 4)
    ctx.r[2] = MIPS_LOAD_U128(lo32(ctx.r[4]));
    MIPS_RAM_STORE_U128(lo32(ctx.r[29]), ctx.r[2]);
    set64(ctx.r[2], MIPS_LOAD_U64(lo32(ctx.r[4])));
    MIPS_VU0_START(0x1000, 0x40);
    MIPS_VU0_WAIT(0x1000);
    MIPS_VU0_WRITE_CONTROL(0x1000, 31, lo32(ctx.r[2]));
    set32(ctx.r[2], MIPS_VU0_READ_CONTROL(0x1000, 29));
    MIPS_CALL_INDIRECT(lo32(ctx.r[25]), 0x1008)
    MIPS_JUMP_INDIRECT(lo32(ctx.r[25]))
    MIPS_RESUME_BEGIN MIPS_RESUME_END
}

TEST_CASE(memory) {
    using M = ps2::EeMemory;
    for (uint32_t view : {0x20123450u, 0x30123450u, 0x80123450u, 0xA0123450u}) CHECK_EQ(M::fold(view), 0x00123450u);
    CHECK_EQ(M::fold(0x70003FF0), 0x70003FF0u);
    CHECK_EQ(M::fold(0x1100C010), 0x1100C010u);
    CHECK(M::is_device(0x1000A000) && M::is_device(0x12001000) && M::is_device(0xB000F000));
    CHECK(!M::is_device(0x11008000) && !M::is_device(0x70000000) && !M::is_device(0x00100000) && !M::is_device(0x20100000));
}

TEST_MAIN_BEGIN
RUN(memory);
TEST_MAIN_END
