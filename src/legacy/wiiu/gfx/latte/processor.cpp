// Nothing yet: package wiiu-latte puts its own code in this file's place. Who creates a processor before that gets null and works without one.
#include "nue_legacy/wiiu/gfx/latte.hpp"

namespace nue::legacy::wiiu::latte {
std::unique_ptr<Processor> Processor::create(const ProcessorDesc&) { return nullptr; }
}  // namespace nue::legacy::wiiu::latte
