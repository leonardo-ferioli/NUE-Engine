// Nothing yet: the package switch-audio-effects puts its own code in this file's place. It is here so that what calls it links meanwhile.
#include "effects.hpp"

namespace nue::legacy::nx {
std::unique_ptr<Effect> create_effect(EffectKind, uint32_t) { return nullptr; }
}  // namespace nue::legacy::nx
