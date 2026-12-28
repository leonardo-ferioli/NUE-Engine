// ARM946E-S: main processor of the Nintendo DS.
#include "cores.hpp"
#include "run.hpp"

namespace nue::legacy::arm::interp {
uint64_t run_v5te(A32Context& c, uint8_t* base, uint32_t key, const A32InterpCosts* costs) { return run_core<5>(c, base, key, costs); }
}  // namespace nue::legacy::arm::interp
