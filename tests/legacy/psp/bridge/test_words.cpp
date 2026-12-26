// The words of generated code over the PSP's memory: they compile, and the uncached view is the same memory.
#define MIPS_CONTEXT ::nue::legacy::mips::AllegrexContext
#include "nue_legacy/psp/bridge/recomp.h"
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
    MIPS_CALL_INDIRECT(lo32(ctx.r[25]), 0x1008)
    MIPS_JUMP_INDIRECT(lo32(ctx.r[25]))
}

TEST_CASE(memory) {
    using M = psp::Memory;
    CHECK_EQ(M::fold(0x48804000), 0x08804000u);
    CHECK_EQ(M::fold(0x44000000), 0x04000000u);
    CHECK_EQ(M::fold(0x88000000), 0x08000000u);
    CHECK_EQ(M::code_mask & 0x48804000u, 0x08804000u);
}

TEST_MAIN_BEGIN
RUN(memory);
TEST_MAIN_END
