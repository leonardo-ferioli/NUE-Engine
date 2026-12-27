#include "a32/emit/writer.hpp"

namespace nue::legacy::arm::tool::a32 {

Facts facts_of(Unit& unit) {
    Facts f;
    for (const Pointer& p : unit.program.pointers) f.pointers.emplace(uint32_t(p.at), uint32_t(p.target));
    for (const Import& i : unit.program.imports) f.imports.insert(uint32_t(i.slot));
    f.costs = read_costs(unit);
    return f;
}
Facts facts_of(Unit& unit, const Image& image, const Analysis& analysis) {
    Facts f = facts_of(unit);
    if (!f.costs.all_flags) f.flags = program_flags(analysis, image);
    return f;
}

}  // namespace nue::legacy::arm::tool::a32
