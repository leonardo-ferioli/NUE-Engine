#include "cores.hpp"
#include "misses.hpp"
#include "nue_legacy/arm/stop.hpp"

namespace nue::legacy::arm {

A32InterpResult a32_interpret(A32Context& c, uint8_t* base, uint32_t key, Isa isa, const A32InterpCosts* costs) {
    interp::note(c, base, key);
    switch (isa) {
        case Isa::V4T: return {interp::run_v4t(c, base, key, costs)};
        case Isa::V5TE: return {interp::run_v5te(c, base, key, costs)};
        case Isa::V6K: return {interp::run_v6k(c, base, key, costs)};
        default: stop("arm: the interpreter is to run %s code at %08x, and knows only v4t, v5te and v6k", isa_name(isa), key & ~1u);
    }
}

}  // namespace nue::legacy::arm
