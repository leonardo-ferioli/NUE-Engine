#pragma once
#include "nue_legacy/ps4/bridge/abi.hpp"

#include <string>

namespace nue::legacy::ps4::system::process {

// printf's language with the console's sizes (long is 64 bits, wchar_t 32) for the messages libkernel prints. %n is read and ignored, as in the kernel's own; a long double is not
// read either ("?"), because the C library has a printf of its own for what a title shows.
std::string format(const char* text, VarArgs& arguments);

}  // namespace nue::legacy::ps4::system::process
