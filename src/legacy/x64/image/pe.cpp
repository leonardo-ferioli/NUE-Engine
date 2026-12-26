// PE32+ images: sections, relocations, imports by name and by ordinal (delay-loaded ones too), exports, thread-local storage callbacks (image.h). Package x64-image-pe.
#include "image.h"

namespace nue::x64recomp {

bool read_pe(const std::vector<uint8_t>&, Image&, std::string& error) { error = "PE images are not read yet"; return false; }

}  // namespace nue::x64recomp
