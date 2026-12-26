// nue_x64_recomp, family "mmx": MMX, on the registers of the x87 unit.
// The code it writes calls the helpers of include/nue_legacy/x64/x64_mmx.h. Package x64-emit-mmx. Nothing is registered yet: the tool reports these
// instructions as not translated.
#include "families.h"

namespace nue::x64recomp {

void register_mmx(Registry&) {}

}  // namespace nue::x64recomp
