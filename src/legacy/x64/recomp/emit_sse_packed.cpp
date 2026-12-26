// nue_x64_recomp, family "sse_packed": packed integer and float instructions from SSE to SSE4.2.
// The code it writes calls the helpers of include/nue_legacy/x64/x64_sse_packed.h. Package x64-emit-sse-packed. Nothing is registered yet: the tool reports these
// instructions as not translated.
#include "families.h"

namespace nue::x64recomp {

void register_sse_packed(Registry&) {}

}  // namespace nue::x64recomp
