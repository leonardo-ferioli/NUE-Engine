// printf for the guest: DbgPrint and the Rtl...printf functions. The arguments are the guest's words. Nothing of the host's C library reaches the result: neither its locale
// nor how it writes a pointer, an exponent or infinity.
#pragma once
#include "kernel.hpp"

#include <string>

namespace nue::legacy::xbox::system {

std::string format(Kernel& k, uint32_t text, VarArgs arguments);

}  // namespace nue::legacy::xbox::system
