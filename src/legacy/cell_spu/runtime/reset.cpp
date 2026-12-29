// reset(): a program before its first instruction.
#include "nue_legacy/cell_spu/runtime.hpp"

namespace nue::legacy::cell_spu {

void reset(SPUContext& ctx, uint8_t* ls, SPUHost& host, uint32_t entry) {
    ctx = SPUContext{};
    spu_preferred(ctx.r[1], kLocalStore - 16);                          // the last quadword: the frame of nobody, with a back chain of 0 in it
    ctx.pc = entry & kCodeMask;
    ctx.ls = ls;
    ctx.host = &host;
}

}  // namespace nue::legacy::cell_spu
