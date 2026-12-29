// A module as bgfx takes it: the file format of its shader compiler (version 13), with the code of the renderer inside and the list of uniforms around it.
#pragma once

#include "../spirv/pixel.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace nue::legacy::raster::shader {

enum class Target { spirv, dxbc, glsl, glsl_es, msl };     // Vulkan; Direct3D 11 and 12; OpenGL; OpenGL ES; Metal

// The names of the textures' uniforms. With `fetched` the second one, which only OpenGL has (cross.hpp).
std::string texture_name(uint32_t stage, bool fetched = false);

// Empty with the reason in `error` when the module does not go through.
std::vector<uint8_t> pack_vertex(const spirv::Words& module, Target target, std::string& error);
std::vector<uint8_t> pack_pixel(const spirv::PixelModule& module, Target target, std::string& error);

}  // namespace nue::legacy::raster::shader
