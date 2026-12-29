#include "disc/host_file.hpp"

#include "nue/core.h"
#include "nue/storage.h"
#include "read.hpp"

namespace nue::legacy::dol::loader {
namespace {
constexpr size_t kOpen = 16;
}  // namespace

std::string join(const std::string& folder, std::string_view name) {
    std::string s = folder;
    if (!s.empty() && s.back() != ':' && s.back() != '/' && s.back() != '\\') s += '/';
    return s.append(name);
}

bool load_file(const std::string& path, std::vector<uint8_t>& out, std::string* error) {
    out.clear();
    void* data = nullptr;
    size_t size = 0;
    const nue_result r = nue_file_load(path.c_str(), &data, &size);
    if (NUE_FAILED(r)) return give(error, "%s: %s", path.c_str(), r == NUE_ERR_NOT_FOUND ? "there is no such file" : nue_result_name(r));
    const uint8_t* const bytes = static_cast<const uint8_t*>(data);
    out.assign(bytes, bytes + size);
    nue_free(data);
    return true;
}

std::shared_ptr<HostFile> HostFile::open(const std::string& path) {
    nue_file file = 0;
    if (NUE_FAILED(nue_file_open(path.c_str(), NUE_OPEN_READ, &file))) return nullptr;
    return std::make_shared<HostFile>(file);
}

HostFile::~HostFile() { nue_file_close(file_); }

bool HostFile::read(uint64_t offset, std::span<uint8_t> to) const {
    while (!to.empty()) {
        size_t n = 0;
        if (NUE_FAILED(nue_file_read_at(file_, offset, to.data(), to.size(), &n)) || n == 0) return false;
        offset += n;
        to = to.subspan(n);
    }
    return true;
}

uint64_t HostFile::size() const {
    uint64_t n = 0;
    return NUE_FAILED(nue_file_size(file_, &n)) ? 0 : n;
}

std::shared_ptr<HostFile> OpenFiles::get(const std::string& path) {
    const auto known = [&]() -> std::shared_ptr<HostFile> {
        for (auto e = last_.begin(); e != last_.end(); ++e)
            if (e->path == path) {
                last_.splice(last_.begin(), last_, e);
                return last_.front().file;
            }
        return nullptr;
    };
    {
        const std::lock_guard lock(mutex_);
        if (std::shared_ptr<HostFile> file = known()) return file;
    }
    std::shared_ptr<HostFile> opened = HostFile::open(path);                // outside the lock: other threads go on reading what is open
    if (!opened) return nullptr;
    std::shared_ptr<HostFile> oldest;                                       // closed after the lock, and after the last thread that reads it
    const std::lock_guard lock(mutex_);
    if (std::shared_ptr<HostFile> file = known()) return file;
    last_.push_front({path, opened});
    if (last_.size() > kOpen) {
        oldest = std::move(last_.back().file);
        last_.pop_back();
    }
    return opened;
}

}  // namespace nue::legacy::dol::loader
