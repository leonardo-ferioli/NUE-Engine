// The file system of a disc. Names are compared without regard to case, with or without the `;1` that they end with on the disc, and with either slash.
#pragma once

#include "nue_legacy/disc/disc.hpp"

#include <unordered_map>
#include <utility>

namespace nue::legacy::disc {

struct File {
    std::string name;                      // as the disc spells it, without `;1`
    uint32_t sector = 0, size = 0;
    bool folder = false;
    uint16_t xa_attributes = 0;            // CD-ROM XA: bit 12 form 2, 13 interleaved, 14 CD audio
    uint8_t date[7] = {};                  // year - 1900, month, day, hour, minute, second, offset in quarters of an hour
    uint8_t flags = 0;                     // of its record: bit 0 hidden, 1 folder, 2 belongs to the file with the same name
    uint8_t unit = 0, gap = 0;             // an interleaved file: `unit` sectors of it, `gap` of others, and again. unit 0: its sectors follow each other
    uint8_t xa_file = 0;                   // CD-ROM XA: the file number in the subheaders of its sectors
    uint16_t version = 1;                  // the number behind the `;`
};

class FileSystem {
public:
    // False with a message when sector 16 is not a volume descriptor. The disc must outlive the file system.
    bool mount(Disc& disc, std::string* error);
    const std::string& volume() const { return volume_; }
    bool find(const std::string& path, File* out) const;            // "SYSTEM.CNF", "/PSP_GAME/PARAM.SFO", "\\DATA\\A.BIN;1"; "" is the root folder
    bool list(const std::string& folder, std::vector<File>* out) const;     // in the disc's order, which is that of the names; without the entries for the folder itself and the one above
    // `bytes` from `offset`, of files with 2048 bytes a sector. Returns how many were read.
    uint32_t read(const File& file, uint32_t offset, void* out, uint32_t bytes) const;
    bool read_all(const std::string& path, std::vector<uint8_t>* out) const;        // false also when only a part could be read; `out` has that part
    // The file whose sectors hold `sector`; null name when none does. Some games only use numbers.
    bool at_sector(uint32_t sector, std::string* path) const;       // "DATA/A.BIN"
private:
    struct Extent { uint32_t first = 0, end = 0, reach = 0; uint8_t unit = 0, gap = 0; std::string path; };       // `reach`: the furthest end of this one and all before it

    bool read_folder(const File& folder, std::vector<File>* out) const;
    const std::vector<File>* files_of(const File& folder) const;
    void make_index() const;

    Disc* disc_ = nullptr;
    File root_;
    std::string volume_;
    mutable std::unordered_map<uint32_t, std::vector<File>> folders_;               // the folders that were read, by their first sector
    mutable std::vector<Extent> extents_;                                           // every file, by its first sector: made when at_sector is asked for the first time
    mutable bool indexed_ = false;
};

// Writes a disc for tests: files by path ("DATA/A.BIN"), in the order given, as an image of 2048-byte sectors (from_memory).
// The files' sectors are in the order given, the records of a folder in the order of the names, as the standard wants them. A path that ends with a slash is an empty folder. The same path again replaces the file.
class ImageBuilder {
public:
    void add(const std::string& path, std::vector<uint8_t> bytes) { files_.push_back({path, std::move(bytes)}); }
    std::vector<uint8_t> build(const std::string& volume) const;
private:
    struct Entry { std::string path; std::vector<uint8_t> bytes; };
    std::vector<Entry> files_;
};

}  // namespace nue::legacy::disc
