// The PlayStation 2's I/O processor in its own memory. Its users say Profile::iop in the options.
#include "nue_legacy/ps2/ps2.hpp"
#include "run.hpp"

template class nue::legacy::mips::Interpreter<nue::legacy::mips::R3000Context, nue::legacy::ps2::IopMemory>;
