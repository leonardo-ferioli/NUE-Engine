#pragma once
#include "xone/abi.hpp"

namespace nue::d3d11x::xone {

void* make_adapter();                                               // for the title, with one reference
HResult DXGIXPresentArray(uint32_t interval, uint32_t threshold, uint32_t flags, uint32_t count, void* const* chains, const void* parameters);

}  // namespace nue::d3d11x::xone
