// nue_x64_recomp, family "bits": shl shr sar rol ror rcl rcr shld shrd bt bts btr btc bsf bsr popcnt lzcnt tzcnt andn bextr blsi blsmsk blsr crc32.
// The code it writes calls the helpers of include/nue_legacy/x64/x64_bits.h. Package x64-emit-bits. Nothing is registered yet: the tool reports these
// instructions as not translated.
#include "families.h"

namespace nue::x64recomp {

void register_bits(Registry&) {}

}  // namespace nue::x64recomp
