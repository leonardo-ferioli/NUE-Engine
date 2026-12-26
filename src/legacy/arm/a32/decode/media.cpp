// Written by the package arm-a32-media.
#include "a32/decode/tables.hpp"

namespace nue::legacy::arm::tool::a32 {
bool decode_media(Instr&, ArmRow, uint32_t) { return false; }
bool decode_media(Instr&, ThumbRow, uint32_t) { return false; }
}  // namespace nue::legacy::arm::tool::a32
