// nue_x64_recomp, family "sse_scalar": scalar float and double arithmetic, conversions, comiss and ucomiss, rounding, and the moves (movaps movups movss movsd movd movq and the rest).
// The code it writes calls the helpers of include/nue_legacy/x64/x64_sse_scalar.h. Package x64-emit-sse-scalar. Nothing is registered yet: the tool reports these
// instructions as not translated.
#include "families.h"

namespace nue::x64recomp {

void register_sse_scalar(Registry&) {}

}  // namespace nue::x64recomp
