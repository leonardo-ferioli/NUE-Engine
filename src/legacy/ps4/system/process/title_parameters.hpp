#pragma once
#include "nue_legacy/ps4/loader/param_sfo.hpp"

#include <string>

namespace nue::legacy::ps4::system::process {

// /app0/sce_sys/param.sfo, read when it is first asked for. Empty when the title has none.
const loader::ParamSfo& title_parameters();
std::string title_id();                                                     // what the file says, or else what the host program says (SystemConfig)

// Bits of its ATTRIBUTE.
enum TitleAttribute : uint32_t { kSixProcessors = 1u << 15, kSevenProcessors = 1u << 16, kNeoMode = 1u << 23 };

}  // namespace nue::legacy::ps4::system::process
