// Which status flags each instruction really has to compute (program.h). Package x64-analyse-control writes the data flow over the blocks; until then every flag an
// instruction defines counts as read, which is correct and slow.
#include "program.h"

namespace nue::x64recomp {

void compute_flag_liveness(const Program&, Function& function) {
    for (Step& s : function.steps) s.live_flags = kStatusFlags;
}

}  // namespace nue::x64recomp
