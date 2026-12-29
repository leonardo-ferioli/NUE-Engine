#include "bytes.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <system_error>

namespace nue::legacy::dreamcast {
namespace {

namespace fs = std::filesystem;

class MemorySource final : public ByteSource {
public:
    explicit MemorySource(std::vector<uint8_t> bytes) : bytes_(std::move(bytes)) {}
    uint64_t size() const override { return bytes_.size(); }
    bool read(uint64_t at, void* out, size_t bytes) override {
        if (at > bytes_.size() || bytes > bytes_.size() - at) return false;
        if (bytes) std::memcpy(out, bytes_.data() + at, bytes);
        return true;
    }
private:
    std::vector<uint8_t> bytes_;
};

bool seek(std::FILE* file, uint64_t at, int from) {
#ifdef _WIN32
    return _fseeki64(file, int64_t(at), from) == 0;
#else
    return fseeko(file, off_t(at), from) == 0;
#endif
}
int64_t tell(std::FILE* file) {
#ifdef _WIN32
    return _ftelli64(file);
#else
    return int64_t(ftello(file));
#endif
}

class FileSource final : public ByteSource {
public:
    FileSource(std::FILE* file, uint64_t size) : file_(file), size_(size) {}
    ~FileSource() override { std::fclose(file_); }
    uint64_t size() const override { return size_; }
    bool read(uint64_t at, void* out, size_t bytes) override {
        if (at > size_ || bytes > size_ - at) return false;
        if (at != at_ && !seek(file_, at, SEEK_SET)) { at_ = kUnknown; return false; }       // sectors are mostly read one after the other: no seek then, which would throw the buffer away
        const bool whole = std::fread(out, 1, bytes, file_) == bytes;
        at_ = whole ? at + bytes : kUnknown;
        return whole;
    }
private:
    static constexpr uint64_t kUnknown = UINT64_MAX;
    std::FILE* file_;
    uint64_t size_, at_ = kUnknown;
};

class Sectors final : public TrackData {
public:
    Sectors(std::shared_ptr<ByteSource> bytes, uint64_t offset, uint32_t sector_bytes) : bytes_(std::move(bytes)), offset_(offset), sector_bytes_(sector_bytes) {}
    bool read(uint32_t index, uint8_t out[2448]) override { return bytes_->read(offset_ + uint64_t(index) * sector_bytes_, out, sector_bytes_); }
private:
    std::shared_ptr<ByteSource> bytes_;
    uint64_t offset_;
    uint32_t sector_bytes_;
};

#ifdef _WIN32
bool is_utf8(const std::string& text) {
    for (size_t i = 0; i < text.size();) {
        const uint8_t c = uint8_t(text[i]);
        const size_t more = c < 0x80 ? 0 : c >= 0xC2 && c < 0xE0 ? 1 : c >= 0xE0 && c < 0xF0 ? 2 : c >= 0xF0 && c < 0xF5 ? 3 : 4;
        if (more == 4 || i + more >= text.size()) return false;
        for (size_t k = 1; k <= more; ++k) if ((uint8_t(text[i + k]) & 0xC0) != 0x80) return false;
        i += more + 1;
    }
    return true;
}
#endif

// A name out of a text file, whose encoding nobody says: UTF-8 when it can be that, otherwise each byte a character.
fs::path path_of(const std::string& name) {
#ifdef _WIN32
    std::wstring wide;
    if (is_utf8(name)) return fs::path(std::u8string(name.begin(), name.end()));
    for (const char c : name) wide.push_back(wchar_t(uint8_t(c)));
    return fs::path(wide);
#else
    return fs::path(name);
#endif
}

std::string lower(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    return text;
}
std::string generic(const fs::path& path) {
    const std::u8string text = path.generic_u8string();
    return std::string(text.begin(), text.end());
}

}  // namespace

std::shared_ptr<ByteSource> memory_source(std::vector<uint8_t> bytes) { return std::make_shared<MemorySource>(std::move(bytes)); }

std::shared_ptr<ByteSource> file_source(const fs::path& path) {
    std::error_code e;
    if (path.empty() || fs::is_directory(path, e)) return nullptr;
#ifdef _WIN32
    std::FILE* file = _wfopen(path.c_str(), L"rb");
#else
    std::FILE* file = std::fopen(path.c_str(), "rb");
#endif
    if (!file) return nullptr;
    const int64_t size = seek(file, 0, SEEK_END) ? tell(file) : -1;
    if (size < 0) { std::fclose(file); return nullptr; }
    return std::make_shared<FileSource>(file, uint64_t(size));
}

std::shared_ptr<ByteSource> find_file(const std::string& path, fs::path* found) {
    try {
        *found = fs::path(path);
        if (auto file = file_source(*found)) return file;
    } catch (const std::system_error&) {}                          // characters that the system's encoding does not have
    const fs::path other = path_of(path);
    auto file = file_source(other);
    if (file) *found = other;
    return file;
}

std::shared_ptr<ByteSource> find_beside(const fs::path& sheet, const std::string& name) {
    const fs::path folder = sheet.parent_path();
    if (auto file = file_source(folder / path_of(name))) return file;
    const size_t slash = name.find_last_of("/\\");
    const fs::path last = path_of(slash == std::string::npos ? name : name.substr(slash + 1));
    if (auto file = file_source(folder / last)) return file;
    const std::string wanted = lower(generic(last));
    std::error_code e;
    for (fs::directory_iterator it(folder.empty() ? fs::path(".") : folder, e), end; !e && it != end; it.increment(e))
        if (lower(generic(it->path().filename())) == wanted) return file_source(it->path());
    return nullptr;
}

std::shared_ptr<TrackData> sectors_of(std::shared_ptr<ByteSource> bytes, uint64_t offset, uint32_t sector_bytes) { return std::make_shared<Sectors>(std::move(bytes), offset, sector_bytes); }
std::shared_ptr<TrackData> track_data(std::vector<uint8_t> bytes, uint32_t sector_bytes) { return sectors_of(memory_source(std::move(bytes)), 0, sector_bytes); }

}  // namespace nue::legacy::dreamcast
