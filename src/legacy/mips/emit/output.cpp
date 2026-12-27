#include "emit/groups.hpp"

namespace nue::legacy::mips::recomp {

// Not written yet: the files of the output.
bool write_output(const Program&, const Config&, const Analysis&, Problems& problems) {
    problems.add(0, "the emitter's driver is not written yet");
    return true;
}

}  // namespace nue::legacy::mips::recomp
