// What the subjects and their compiler ask for: the host functions behind the imports of the guest, and the text that both sides write into.
#pragma once
#include "nue_legacy/arm/a64/context.h"

#include <map>
#include <string>

namespace a64_compiled {

std::map<std::string, nue::legacy::arm::A64Function> imports();
// What was said since the last call.
std::string said();

}  // namespace a64_compiled
