// The reference of the drawing tests: Level B over the Direct3D 11 of the PC. It gets the original DXBC, so nothing of the translator is involved. Windows only.
#pragma once
#include "nue_legacy/d3d11x/gpu.hpp"
#include <memory>
#include <string>

namespace d3d11x_test {
// software: WARP, Microsoft's software renderer. Null when there is no Direct3D 11.
std::unique_ptr<nue::d3d11x::Gpu> create_d3d11_gpu(bool software, std::string* why);
bool d3d11_lost(nue::d3d11x::Gpu& gpu);   // the device was removed: something ran for too long
}
