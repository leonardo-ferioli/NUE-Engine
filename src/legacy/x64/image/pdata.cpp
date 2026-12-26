// .pdata of a PE image: the extent of every function that is not a leaf, fragments, and the places catch blocks return to (image.h). Package x64-image-pe.
#include "image.h"

namespace nue::x64recomp {

bool read_pdata(Image&, uint64_t, uint64_t, std::string& error) { error = ".pdata is not read yet"; return false; }

}  // namespace nue::x64recomp
