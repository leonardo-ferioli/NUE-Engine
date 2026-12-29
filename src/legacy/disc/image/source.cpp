#include "image/source.hpp"

#include "nue/core.h"

#include <algorithm>
#include <cstring>

namespace nue::legacy::disc {

bool Source::read(uint64_t offset, void* out, size_t bytes) {
    auto* to = static_cast<uint8_t*>(out);
    const uint64_t end = size(), left = offset < end ? end - offset : 0;
    const size_t inside = left < bytes ? size_t(left) : bytes;
    if (inside < bytes) std::memset(to + inside, 0, bytes - inside);
    return inside == 0 || get(offset, to, inside);
}

bool MemorySource::get(uint64_t offset, uint8_t* out, size_t bytes) {
    std::memcpy(out, bytes_.data() + size_t(offset), bytes);
    return true;
}

std::unique_ptr<FileSource> FileSource::open(const std::string& path, uint32_t read_ahead, std::string* error) {
    nue_file file = 0;
    uint64_t size = 0;
    if (NUE_FAILED(nue_file_open(path.c_str(), NUE_OPEN_READ, &file))) {
        *error = std::string("it cannot be opened: ") + nue_get_last_error_message();
        return nullptr;
    }
    if (NUE_FAILED(nue_file_size(file, &size))) {
        nue_file_close(file);
        *error = "its size cannot be read";
        return nullptr;
    }
    return std::unique_ptr<FileSource>(new FileSource(file, size, std::max(read_ahead, 4096u)));
}

FileSource::~FileSource() { nue_file_close(file_); }

bool FileSource::from_file(uint64_t offset, void* out, size_t bytes) {
    size_t got = 0;
    return NUE_SUCCEEDED(nue_file_read_at(file_, offset, out, bytes, &got)) && got == bytes;
}

bool FileSource::get(uint64_t offset, uint8_t* out, size_t bytes) {
    constexpr size_t kAfterJump = 16 * 1024;
    while (bytes) {
        if (offset >= begin_ && offset - begin_ < filled_) {
            const size_t at = size_t(offset - begin_), part = std::min(bytes, filled_ - at);
            std::memcpy(out, buffer_.data() + at, part);
            offset += part;
            out += part;
            bytes -= part;
            continue;
        }
        const bool goes_on = offset == begin_ + filled_;           // also at the very beginning
        if (bytes >= buffer_.size()) {                             // more than the buffer holds: past it
            begin_ = offset + bytes;
            filled_ = 0;
            return from_file(offset, out, bytes);
        }
        size_t ahead = goes_on ? buffer_.size() : std::min(buffer_.size(), std::max(kAfterJump, bytes));
        ahead = size_t(std::min<uint64_t>(ahead, size_ - offset));
        begin_ = offset;
        filled_ = 0;
        if (!from_file(offset, buffer_.data(), ahead)) return false;
        filled_ = ahead;
    }
    return true;
}

bool read_small_file(const std::string& path, size_t most, std::vector<uint8_t>* out) {
    std::string error;
    const auto file = FileSource::open(path, 4096, &error);
    if (!file || file->size() > most) return false;
    out->resize(size_t(file->size()));
    return file->read(0, out->data(), out->size());
}

}  // namespace nue::legacy::disc
