// The PlayStation's processor in its console's memory.
#include "nue_legacy/ps1/ps1.hpp"
#include "run.hpp"

template class nue::legacy::mips::Interpreter<nue::legacy::mips::R3000Context, nue::legacy::ps1::Memory>;
