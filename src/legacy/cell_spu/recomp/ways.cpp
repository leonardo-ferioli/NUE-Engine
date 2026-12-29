#include "recomp/ways.hpp"

namespace nue::legacy::cell_spu::tool {

Way way_to(const Unit& u, const Function& f, uint32_t from, uint32_t to, bool enables) {
    const Function* const owner = u.function_of(to);
    if (!owner) return {Way::Out, to, false};
    if (owner != &f) return {Way::Other, to, false};
    return {Way::Here, to, enables || (to <= from && u.options.loop_checks)};
}

Way way_on(const Unit& u, const Function& f, uint32_t from) {
    Way way = way_to(u, f, from, next(from));
    way.looks = false;
    return way;
}

}  // namespace nue::legacy::cell_spu::tool
