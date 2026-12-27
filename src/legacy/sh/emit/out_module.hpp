#pragma once

#include "emit/out_names.hpp"

namespace nue::legacy::sh::recomp {

// <name>.module.cpp: the CodeModule (include/nue_legacy/sh/module.hpp) of everything that was translated.
std::string module_text(const Program& program, const Config& config, const Analysis& analysis, const Names& names);

}  // namespace nue::legacy::sh::recomp
