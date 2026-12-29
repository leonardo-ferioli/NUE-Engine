// Where images come from: files, or bytes in memory.
#pragma once

#include "nue_legacy/dreamcast/loader/disc.hpp"

#include <filesystem>

namespace nue::legacy::dreamcast {

class ByteSource {
public:
    virtual ~ByteSource() = default;
    virtual uint64_t size() const = 0;
    virtual bool read(uint64_t at, void* out, size_t bytes) = 0;   // all of them, or false
};
std::shared_ptr<ByteSource> memory_source(std::vector<uint8_t> bytes);
// Null when it cannot be opened.
std::shared_ptr<ByteSource> file_source(const std::filesystem::path& path);
// `path` as a program gets it from its user: in the system's own encoding, or in UTF-8.
std::shared_ptr<ByteSource> find_file(const std::string& path, std::filesystem::path* found);
// A file that a sheet names, beside the sheet: as it is written, without the folders that it had where the sheet was made, or with other capitals.
std::shared_ptr<ByteSource> find_beside(const std::filesystem::path& sheet, const std::string& name);

// The sectors that follow each other from byte `offset`.
std::shared_ptr<TrackData> sectors_of(std::shared_ptr<ByteSource> bytes, uint64_t offset, uint32_t sector_bytes);

// The formats: each takes a file that is open and says what is wrong with it without its name, which open_disc puts before.
using Opened = std::shared_ptr<ByteSource>;
std::unique_ptr<GdDisc> read_gdi(const Opened& file, const std::filesystem::path& path, std::string* error);
std::unique_ptr<GdDisc> read_cue(const Opened& file, const std::filesystem::path& path, std::string* error);
std::unique_ptr<GdDisc> read_cdi(const Opened& file, std::string* error);
std::unique_ptr<GdDisc> read_image(const Opened& file, const std::string& name, std::string* error);       // one track, or a program

}  // namespace nue::legacy::dreamcast
