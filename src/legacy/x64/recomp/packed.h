// The two halves of the family "sse_packed" (emit_sse_packed.cpp).
#pragma once
#include "families.h"
#include "lane_ops.h"

namespace nue::x64recomp {

void register_sse_packed_float(Registry& r);       // emit_sse_packed_float.cpp
void register_sse_packed_integer(Registry& r);     // emit_sse_packed_integer.cpp

}  // namespace nue::x64recomp
