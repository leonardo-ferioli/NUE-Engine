// The functions of NVN by name. Whoever writes some has a file with their rows; Nvn::find looks in all of them, and guest/ gives them to the title through it.
#pragma once
#include <span>

namespace nue::legacy::nx {

struct NvnRow { const char* name; void* function; bool accepted = false; };                 // accepted: it does nothing, and says so in the log the first time
std::span<const NvnRow> object_rows();          // objects/rows.cpp: device, queue, pools, buffers, textures, samplers, programs, sync, window
std::span<const NvnRow> command_rows();         // commands/rows.cpp: command buffers, state, draws, copies, compute

}  // namespace nue::legacy::nx
