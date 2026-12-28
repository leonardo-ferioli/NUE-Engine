// What was interpreted because nobody had translated it: each key once, for a32_write_misses and for NUE's log.
#pragma once
#include "nue_legacy/arm/a32/run.hpp"

namespace nue::legacy::arm::interp {

// A function begins to be interpreted there, or the guest goes on there. From any thread; after the first time it costs one look.
void note(A32Context& c, const uint8_t* base, uint32_t key);

}  // namespace nue::legacy::arm::interp
