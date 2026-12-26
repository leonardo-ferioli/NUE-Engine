// Nothing yet: package ps3-rsx puts its own code in this file's place. Who creates a processor before that gets null and works without one.
#include "nue_legacy/ps3/gfx/rsx.hpp"

namespace nue::legacy::ps3::rsx {
std::unique_ptr<Processor> Processor::create(const ProcessorDesc&) { return nullptr; }
}  // namespace nue::legacy::ps3::rsx
