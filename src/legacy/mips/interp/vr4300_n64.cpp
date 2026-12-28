// The Nintendo 64's processor in its console's memory.
#include "nue_legacy/n64/n64.hpp"
#include "run.hpp"

template class nue::legacy::mips::Interpreter<nue::legacy::mips::Vr4300Context, nue::legacy::n64::Memory>;
