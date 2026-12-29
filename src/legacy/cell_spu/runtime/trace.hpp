// NUE_SPU_TRACE=1 in the environment: which recompiled images run, and which code runs without a translation, each once, in NUE's log.
#pragma once
#include "runtime/extent.hpp"

namespace nue::legacy::cell_spu {

bool trace();
void trace_image(const Place& place);                                   // it begins to run
// Code that has to be interpreted, for the first time. `known`: the image that it lies in, if any. One line in every process, and all of them with the switch.
void trace_missed(const uint8_t* ls, uint32_t pc, const Extent& extent, uint64_t hash, const Place& known);

}  // namespace nue::legacy::cell_spu
