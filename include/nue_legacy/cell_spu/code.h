// The one header the output of nue_spu_recomp includes. A line of generated code uses the helpers of ops.h (spu_a(ra, rb), spu_shufb(ra, rb, rc) ...) and what is here.
// Compile it with clang and -fno-strict-aliasing -ffp-contract=off.
#pragma once
#include "nue_legacy/cell_spu/runtime.hpp"
#include "nue_legacy/cell_spu/ops.h"

#define SPU_FUNC(name) void name([[maybe_unused]] ::nue::legacy::cell_spu::SPUContext& __restrict ctx, [[maybe_unused]] uint8_t* __restrict ls)

// Leaves the function; run() goes on at `to`.
#define SPU_GO(to) do { ctx.pc = (to) & ::nue::legacy::cell_spu::kCodeMask; return; } while (0)
// A guest call: straight to the function, and out when it did not come back to the instruction after it.
#define SPU_CALL(function, next) do { function(ctx, ls); if (ctx.pc != (next) || ctx.leave) [[unlikely]] return; } while (0)
// Channels and stop. The host may end the thread, or have put new code into the local store.
#define SPU_RDCH(rt, channel, next) do { ctx.pc = (next); spu_preferred(rt, ctx.host->read(ctx, channel)); if (ctx.leave) [[unlikely]] return; } while (0)
#define SPU_RCHCNT(rt, channel) spu_preferred(rt, ctx.host->count(ctx, channel))
#define SPU_WRCH(channel, value, next) do { const uint32_t seen = ctx.image_changed; ctx.pc = (next); ctx.host->write(ctx, channel, value); \
    if (ctx.leave || ctx.image_changed != seen) [[unlikely]] return; } while (0)
#define SPU_STOP(code, next) do { ctx.pc = (next); ctx.host->stop(ctx, code); return; } while (0)
#define SPU_HALT(next) do { ctx.pc = (next); ctx.host->halt(ctx); return; } while (0)
