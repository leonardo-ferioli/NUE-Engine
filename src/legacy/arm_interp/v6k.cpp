// ARM11 with VFPv2: Nintendo 3DS.
#include "cores.hpp"
#include "run.hpp"

namespace nue::legacy::arm::interp {
uint64_t run_v6k(A32Context& c, uint8_t* base, uint32_t key, const A32InterpCosts* costs) { return run_core<6>(c, base, key, costs); }
}  // namespace nue::legacy::arm::interp
