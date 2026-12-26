#pragma once
#include "nue_legacy/d3d11x/dxbc.hpp"

namespace nue::d3d11x::dxbc {
ParseResult read_tokens(std::span<const uint32_t> words, Shader& out);   // tokens.cpp: a SHDR/SHEX chunk
}
