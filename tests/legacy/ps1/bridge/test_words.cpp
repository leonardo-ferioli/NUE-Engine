// The words of generated code over the PlayStation's memory: they compile, and addresses fold as the console's views do.
#define MIPS_CONTEXT ::nue::legacy::mips::R3000Context
#define MIPS_CHECKED_RETURNS
#include "nue_legacy/ps1/bridge/recomp.h"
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
    MIPS_GTE_COMMAND(0x1000, 0x4A180001);
    MIPS_GTE_WRITE_DATA(1, lo32(ctx.r[2]));
    set32(ctx.r[2], MIPS_GTE_READ_CONTROL(31));
    MIPS_CALL_INDIRECT(lo32(ctx.r[25]), 0x1008)
    MIPS_JUMP_INDIRECT(lo32(ctx.r[25]))
    MIPS_RESUME_BEGIN MIPS_RESUME_END
}

TEST_CASE(memory) {
    using M = ps1::Memory;
    CHECK_EQ(M::fold(0x80010000), 0x00010000u);
    CHECK_EQ(M::fold(0xA0010000), M::fold(0x00010000));
    CHECK(M::is_device(0x1F801810) && M::is_device(0xBF801070) && M::is_device(0xFFFE0130));
    CHECK(!M::is_device(0x1F800000) && !M::is_device(0x801FFFFF) && !M::is_device(0xBFC00000));
}

TEST_MAIN_BEGIN
RUN(memory);
TEST_MAIN_END
