// Nothing yet: the package switch-maxwell-spirv puts its own code in this file's place. It is here so that what calls it links meanwhile.
#include "nue_legacy/switch/maxwell/translate.hpp"

namespace nue::legacy::nx::maxwell {
Outcome translate(std::span<const std::byte>, Stage, const Options&, d3d11x::TranslatedShader&, Info&) { return {false, "the translation of shaders is not there yet"}; }
std::string disassemble(std::span<const std::byte>, Stage) { return {}; }
}  // namespace nue::legacy::nx::maxwell
