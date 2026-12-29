// code_hash(): XXH3 of the copy that the Xbox 360 tools have. The recompiler writes these numbers down on one machine, a console's port compares them on another: XXH3 gives the
// same ones on both, whatever vector unit it finds.
#include "nue_legacy/cell_spu/runtime.hpp"

#define XXH_INLINE_ALL
#include <xxhash.h>

namespace nue::legacy::cell_spu {

uint64_t code_hash(std::span<const uint8_t> code) { return XXH3_64bits(code.data(), code.size()); }

}  // namespace nue::legacy::cell_spu
