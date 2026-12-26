#include "a32/emit/writer.hpp"

namespace nue::legacy::arm::tool::a32 {

void translate(Unit& unit) {
    if (unit.program.isa == Isa::V8A32) { unit.problem("{}: 32-bit titles of the Switch are not translated yet", unit.program.name); return; }
    if (unit.program.isa == Isa::V6K) unit.options.flat_memory = true;
    const Image image(unit.program);
    const Analysis analysis = analyse(unit, image);
    for (const auto& [key, function] : analysis.functions) emit(unit, image, analysis, function);
}

}  // namespace nue::legacy::arm::tool::a32
