// printf for the guest: DbgPrint and the Rtl...printf functions. The arguments are the guest's words.
#pragma once
#include "kernel.hpp"

#include <string>

namespace nue::legacy::xbox::system {

std::string format(Kernel& k, uint32_t text, VarArgs arguments);

}  // namespace nue::legacy::xbox::system
