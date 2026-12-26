// nue_x64_recomp, family "atomic": the lock prefix, xchg with memory, cmpxchg, xadd, cmpxchg8b, cmpxchg16b.
// The code it writes calls the helpers of include/nue_legacy/x64/x64_atomic.h. Package x64-emit-memory-ops. Nothing is registered yet: the tool reports these
// instructions as not translated.
#include "families.h"

namespace nue::x64recomp {

void register_atomic(Registry&) {}

}  // namespace nue::x64recomp
