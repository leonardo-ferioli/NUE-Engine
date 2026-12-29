// A vertex program as a shader.
#pragma once
#include "vertex/flags.hpp"

#include <span>

namespace nue::legacy::xbox::gfx::vtx {

nue::d3d11x::TranslatedShader program_shader(const Flags& flags, std::span<const uint32_t> words);      // three words per slot

}  // namespace nue::legacy::xbox::gfx::vtx
