// ELF64 images of PlayStation 4: segments, the dynamic table, relocations, imports and exports by NID (image.h). Package x64-image-elf.
#include "image.h"

namespace nue::x64recomp {

bool read_elf(const std::vector<uint8_t>&, Image&, std::string& error) { error = "ELF images are not read yet"; return false; }

}  // namespace nue::x64recomp
