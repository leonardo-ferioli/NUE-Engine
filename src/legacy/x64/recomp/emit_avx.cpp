// nue_x64_recomp, family "avx": every VEX form (through lane_ops.h), and what only AVX has: broadcasts, vinsertf128, vextractf128, vperm2f128, vpermilps, vmaskmov, vtestps, vzeroupper, vzeroall, F16C.
// The code it writes calls the helpers of include/nue_legacy/x64/x64_avx.h. Package x64-emit-avx. Nothing is registered yet: the tool reports these
// instructions as not translated.
#include "families.h"

namespace nue::x64recomp {

void register_avx(Registry&) {}

}  // namespace nue::x64recomp
