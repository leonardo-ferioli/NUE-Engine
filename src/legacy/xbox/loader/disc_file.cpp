// An image that is a file. NUE's positioned reads need no lock, so neither do those of the disc.
#include "nue_legacy/xbox/loader/xdvdfs.hpp"

#include "nue/storage.h"

#include <memory>

namespace nue::legacy::xbox::loader {
namespace {
struct ImageFile {
    nue_file file = 0;
    ImageFile() = default;
    ImageFile(const ImageFile&) = delete;
    ImageFile& operator=(const ImageFile&) = delete;
    ~ImageFile() { if (file) nue_file_close(file); }
};
}  // namespace

bool Disc::open_file(const std::string& path, Disc& out, std::string* error) {
    const auto image = std::make_shared<ImageFile>();               // the disc and its copies keep it open
    uint64_t size = 0;
    if (NUE_FAILED(nue_file_open(path.c_str(), NUE_OPEN_READ, &image->file)) || NUE_FAILED(nue_file_size(image->file, &size))) {
        if (error) *error = "disc image: cannot open " + path;
        return false;
    }
    return open([image](uint64_t offset, void* buffer, size_t bytes) {
        size_t got = 0;
        return NUE_SUCCEEDED(nue_file_read_at(image->file, offset, buffer, bytes, &got)) && got == bytes;
    }, size, out, error);
}

}  // namespace nue::legacy::xbox::loader
