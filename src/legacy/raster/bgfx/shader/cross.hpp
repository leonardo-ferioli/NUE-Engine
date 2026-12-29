// Our SPIR-V as the text that the renderers other than Vulkan read: SPIRV-Cross, which bgfx carries, does the work. What is ours is to give everything the names and the places where bgfx looks for it.
#pragma once

#include "../spirv/writer.hpp"

#include <string>

namespace nue::legacy::raster::shader {

enum class Language { hlsl, glsl, glsl_es, msl };          // Direct3D 11 and 12, OpenGL 4.3, OpenGL ES 3.1, Metal

const char* language_name(Language language);

// False with the reason in `error` when SPIRV-Cross does not take the module.
bool cross(const spirv::Words& module, spirv::Model stage, Language language, std::string& text, std::string& error);

}  // namespace nue::legacy::raster::shader
