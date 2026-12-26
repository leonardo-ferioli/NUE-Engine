// .eh_frame of an ELF image: the extent of every function, and the landing pads of its call-site tables (image.h). Package x64-image-elf.
#include "image.h"

namespace nue::x64recomp {

bool read_eh_frame(Image&, uint64_t, uint64_t, std::string& error) { error = ".eh_frame is not read yet"; return false; }

}  // namespace nue::x64recomp
