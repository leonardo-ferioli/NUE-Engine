// The PSP's processor in its console's memory.
#include "nue_legacy/psp/psp.hpp"
#include "run.hpp"

template class nue::legacy::mips::Interpreter<nue::legacy::mips::AllegrexContext, nue::legacy::psp::Memory>;
