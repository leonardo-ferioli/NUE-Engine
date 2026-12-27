// The file system of the console's discs (XDVDFS) in an image of one: a dump of the whole disc, where a small video partition comes first, or of the title's partition
// alone. The directories are read and checked when the image is opened. After that a Disc does not change: any number of threads may search it and read from it.
//
//   Disc disc;
//   if (!Disc::open_file("game.iso", disc, &error)) ...
//   const DiscEntry* file = disc.find("media\\intro.xmv");
//   disc.read(*file, 0, buffer, sizeof(buffer), &got);
//
// disc_provider.hpp makes one a root of NUE's virtual file system, disc_programs.hpp finds the executables on it.
#pragma once
#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace nue::legacy::xbox::loader {

inline constexpr uint32_t kDiscSector = 2048;
inline constexpr uint64_t kTitlePartition = 0x18300000;             // where the title's partition begins in a dump of the whole disc
enum DiscAttributes : uint8_t { kDiscReadOnly = 1, kDiscHidden = 2, kDiscSystem = 4, kDiscDirectory = 0x10, kDiscArchive = 0x20, kDiscNormal = 0x80 };

struct DiscEntry {
    std::string name;                                               // UTF-8
    uint32_t sector = 0, size = 0;                                  // in the title's partition; of a directory, those of its table
    uint8_t attributes = 0;
    bool directory() const { return (attributes & kDiscDirectory) != 0; }

    std::string key;                                                // for Disc: the name as it is compared, and places in Disc::all()
    uint32_t parent = 0, first = 0, count = 0;
};

// Reads all of `bytes` at `offset` of the image. False: they cannot be had. Called from as many threads at once as the disc is.
using ReadImage = std::function<bool(uint64_t offset, void* buffer, size_t bytes)>;

class Disc {
public:
    Disc();                                                         // an empty disc
    // `size` is that of the image in bytes. An image that lies is refused with a text that says where: directories that go in a circle or point outside themselves,
    // files that are not whole in the image, names that are none.
    static bool open(ReadImage read, uint64_t size, Disc& out, std::string* error = nullptr);
    static bool open_file(const std::string& path, Disc& out, std::string* error = nullptr);        // a path of the host, or of NUE's virtual file system ("data:game.iso")

    uint64_t partition() const { return partition_; }               // where the title's partition begins in this image
    uint64_t created() const { return created_; }                   // in units of 100 ns since 1601, as the kernel tells time. The disc has no other time for its files

    const DiscEntry& root() const { return entries_.front(); }
    std::span<const DiscEntry> all() const { return entries_; }     // the root first, and every directory before what is in it
    std::span<const DiscEntry> list(const DiscEntry& directory) const;                              // in the order of the names
    const DiscEntry* find(std::string_view path) const;             // "media/intro.xmv" or "Media\\INTRO.XMV"; "" is the root. Null: it is not there
    std::string path(const DiscEntry& entry) const;                 // of an entry of this disc: "media/intro.xmv"

    // Fewer bytes than asked for only at the end of the file. False: the image could not be read.
    bool read(const DiscEntry& file, uint64_t offset, void* buffer, size_t bytes, size_t* got) const;
    bool load(const DiscEntry& file, std::vector<uint8_t>& bytes) const;                            // the whole file

private:
    friend struct DiscScan;
    ReadImage read_;
    uint64_t size_ = 0, partition_ = 0, created_ = 0;
    std::vector<DiscEntry> entries_;
};

}  // namespace nue::legacy::xbox::loader
