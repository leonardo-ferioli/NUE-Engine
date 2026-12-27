// The texts of the output beside the functions themselves, and how a file is written. See module.hpp for what <name>.module.cpp describes and recomp.h for what <name>.h includes.
#pragma once

#include "emit/out_layout.hpp"

#include <filesystem>
#include <string>

namespace nue::legacy::mips::recomp {

std::string header_text(const Layout& layout);                          // out_header.cpp: <name>.h
std::string module_text(const Layout& layout);                          // out_module.cpp: <name>.module.cpp
std::string code_text(const Layout& layout, const std::string& functions);       // out_header.cpp: <name>.<n>.cpp around its functions

// As a C++ string literal, quotes included.
std::string literal(const std::string& text);
// Leaves the file alone when it holds this text already, so that nothing is compiled again. False when it cannot be written.
bool write_file(const std::filesystem::path& path, const std::string& text);

}  // namespace nue::legacy::mips::recomp
