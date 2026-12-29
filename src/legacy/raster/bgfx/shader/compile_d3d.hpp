// HLSL to the byte code that Direct3D 11 and 12 take, with the compiler that is part of Windows (d3dcompiler_47.dll, opened when it is first needed). Elsewhere it gives an error.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace nue::legacy::raster::shader {

bool compile_d3d(const std::string& hlsl, bool pixel, std::vector<uint8_t>& code, std::string& error);

}  // namespace nue::legacy::raster::shader
