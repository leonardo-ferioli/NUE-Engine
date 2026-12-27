// runtime_header of a big-endian test guest: flat memory, the most significant byte first.
#pragma once

#include "nue_legacy/mips/memory.hpp"

#define MIPS_MEMORY ::nue::legacy::mips::FlatBigEndianMemory
