// The file system of a disc. Names are compared without regard to case, with or without the `;1` that they end with on the disc, and with either slash.
#pragma once

#include "nue_legacy/disc/disc.hpp"

namespace nue::legacy::disc {

struct File {
    std::string name;                      // as the disc spells it, without `;1`
    uint32_t sector = 0, size = 0;
    bool folder = false;
    uint16_t xa_attributes = 0;            // CD-ROM XA: bit 12 form 2, 13 interleaved, 14 CD audio
    uint8_t date[7] = {};                  // year - 1900, month, day, hour, minute, second, offset in quarters of an hour
};

class FileSystem {
public:
    // False with a message when sector 16 is not a volume descriptor. The disc must outlive the file system.
    bool mount(Disc& disc, std::string* error);
    const std::string& volume() const { return volume_; }
    bool find(const std::string& path, File* out) const;            // "SYSTEM.CNF", "/PSP_GAME/PARAM.SFO", "\\DATA\\A.BIN;1"; "" is the root folder
    bool list(const std::string& folder, std::vector<File>* out) const;
    // `bytes` from `offset`, of files with 2048 bytes a sector. Returns how many were read.
    uint32_t read(const File& file, uint32_t offset, void* out, uint32_t bytes) const;
    bool read_all(const std::string& path, std::vector<uint8_t>* out) const;
    // The file whose sectors hold `sector`; null name when none does. Some games only use numbers.
    bool at_sector(uint32_t sector, std::string* path) const;
private:
    bool read_folder(const File& folder, std::vector<File>* out) const;
    Disc* disc_ = nullptr;
    File root_;
    std::string volume_;
};

// Writes a disc for tests: files by path ("DATA/A.BIN"), in the order given, as an image of 2048-byte sectors (from_memory).
class ImageBuilder {
public:
    void add(const std::string& path, std::vector<uint8_t> bytes) { files_.push_back({path, std::move(bytes)}); }
    std::vector<uint8_t> build(const std::string& volume) const;
private:
    struct Entry { std::string path; std::vector<uint8_t> bytes; };
    std::vector<Entry> files_;
};

}  // namespace nue::legacy::disc
