// The Emotion Engine in the PlayStation 2's memory.
#include "nue_legacy/ps2/ps2.hpp"
#include "run.hpp"

template class nue::legacy::mips::Interpreter<nue::legacy::mips::R5900Context, nue::legacy::ps2::EeMemory>;
