// The three interpreters, one for each processor: v4t.cpp, v5te.cpp, v6k.cpp. They are files of their own because each is large. How many instructions they ran.
#pragma once
#include "nue_legacy/arm_interp/interp.hpp"

namespace nue::legacy::arm::interp {

uint64_t run_v4t(A32Context& c, uint8_t* base, uint32_t key, const A32InterpCosts* costs);
uint64_t run_v5te(A32Context& c, uint8_t* base, uint32_t key, const A32InterpCosts* costs);
uint64_t run_v6k(A32Context& c, uint8_t* base, uint32_t key, const A32InterpCosts* costs);

}  // namespace nue::legacy::arm::interp
