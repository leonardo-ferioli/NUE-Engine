#include "emit/emit.hpp"

namespace nue::legacy::sm83::recomp {

// Not written yet.
std::string emit_instruction(const Location&, const isa::Instruction&, const Inside&) { return {}; }
bool write_output(const Config&, const Analysis&, Problems& problems) {
    problems.add({}, "the emitter is not written yet");
    return true;
}

}  // namespace nue::legacy::sm83::recomp
