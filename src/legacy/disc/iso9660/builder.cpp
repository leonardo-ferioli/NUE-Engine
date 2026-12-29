#include "iso9660/volume.hpp"
#include "nue_legacy/disc/iso9660.hpp"

#include "nue/core.h"

#include <algorithm>

namespace nue::legacy::disc {

std::vector<uint8_t> ImageBuilder::build(const std::string& volume) const {
    std::vector<VolumeFile> files(files_.size());
    for (size_t i = 0; i < files.size(); ++i) {
        files[i].path = files_[i].path;
        if (files_[i].bytes.size() <= 0xFFFFFFFFu) files[i].size = uint32_t(files_[i].bytes.size());
        else nue_log_write(NUE_LOG_ERROR, "disc", nullptr, 0, "%s is longer than a file on a disc can be, and is empty there", files_[i].path.c_str());
    }
    Volume made = make_volume(volume, files);
    std::vector<uint8_t> image = std::move(made.head);
    image.resize(size_t(made.sectors) * kDataBytes, 0);
    for (size_t i = 0; i < files.size(); ++i) if (made.first[i]) std::copy_n(files_[i].bytes.begin(), files[i].size, image.begin() + std::ptrdiff_t(size_t(made.first[i]) * kDataBytes));
    return image;
}

}  // namespace nue::legacy::disc
