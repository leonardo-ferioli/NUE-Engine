// A file that is nothing but code and its constants, mapped from its first byte: what tests make (image.h). The configuration names the functions.
#include "image.h"

namespace nue::x64recomp {

bool read_raw(const std::vector<uint8_t>& file, Image& out, std::string& error) {
    if (file.empty()) { error = "the file is empty"; return false; }
    out.format = ImageFormat::Raw;
    out.memory = file;
    out.sections.assign(1, {"raw", 0, file.size(), true, false, true});
    return true;
}

}  // namespace nue::x64recomp
