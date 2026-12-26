// Nothing yet: no entry means that all four are read. The package arm-a32-emit.
#include "a32/passes/passes.hpp"

namespace nue::legacy::arm::tool::a32 {
std::map<uint32_t, uint32_t> live_flags(const CodeFunction&, const Analysis&, bool) { return {}; }
}  // namespace nue::legacy::arm::tool::a32
