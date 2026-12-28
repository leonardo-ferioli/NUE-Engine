// ARM7TDMI: Game Boy Advance, second processor of the Nintendo DS.
#include "cores.hpp"
#include "run.hpp"

namespace nue::legacy::arm::interp {
uint64_t run_v4t(A32Context& c, uint8_t* base, uint32_t key, const A32InterpCosts* costs) { return run_core<4>(c, base, key, costs); }
}  // namespace nue::legacy::arm::interp
