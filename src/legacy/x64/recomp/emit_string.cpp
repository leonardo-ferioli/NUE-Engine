// nue_x64_recomp, family "string": movs stos lods cmps scas with rep, repe and repne.
// The code it writes calls the helpers of include/nue_legacy/x64/x64_string.h. Package x64-emit-memory-ops. Nothing is registered yet: the tool reports these
// instructions as not translated.
#include "families.h"

namespace nue::x64recomp {

void register_string(Registry&) {}

}  // namespace nue::x64recomp
