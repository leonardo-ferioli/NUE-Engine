// Files of NUE's virtual file system, as this module needs them: whole ones, and pieces of open ones.
#pragma once
#include <cstdint>
#include <list>
#include <memory>
#include <mutex>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace nue::legacy::dol::loader {

std::string join(const std::string& folder, std::string_view name);
bool load_file(const std::string& path, std::vector<uint8_t>& out, std::string* error);

class HostFile {
public:
    static std::shared_ptr<HostFile> open(const std::string& path);         // null: it cannot be opened
    explicit HostFile(uint32_t file) : file_(file) {}
    ~HostFile();
    HostFile(const HostFile&) = delete;
    HostFile& operator=(const HostFile&) = delete;
    bool read(uint64_t offset, std::span<uint8_t> to) const;                // all of it, or false. From any thread
    uint64_t size() const;
private:
    uint32_t file_;
};

// A game reads a file in many small pieces and opens a few at the same time, so the last ones stay open. From any thread.
class OpenFiles {
public:
    std::shared_ptr<HostFile> get(const std::string& path);
private:
    struct Entry { std::string path; std::shared_ptr<HostFile> file; };
    std::mutex mutex_;
    std::list<Entry> last_;                                                 // the one used last is the first
};

}  // namespace nue::legacy::dol::loader
