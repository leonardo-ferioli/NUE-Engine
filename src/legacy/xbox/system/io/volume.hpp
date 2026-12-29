// The console's drives as folders of NUE's virtual file system, and the files on them that are open. No export is here; read_write.cpp, create.cpp and the others stand on it.
#pragma once
#include "io/records.hpp"
#include "kernel.hpp"

#include "nue/storage.h"

#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace nue::legacy::xbox::system::io {

struct Volume;

// A file, a directory, or a whole volume that somebody has open. All its handles share one, as they share the console's file control block.
struct Node {
    Node(Volume& v, std::string p) : volume(&v), path(std::move(p)) {}
    ~Node() { if (file) nue_file_close(file); }
    Node(const Node&) = delete;
    Node& operator=(const Node&) = delete;

    Volume* volume;
    std::string path;                                               // "" the volume, "\" its root directory, "\Dir\File"
    bool directory = false, deleted = false, delete_pending = false;
    bool dated = false;                                             // the title set its attributes or a time of it: marks.hpp keeps them
    uint32_t attributes = 0;                                        // without kNormal, which stands for none
    uint64_t size = 0;
    int64_t creation = 0, access = 0, write = 0;                    // 100 ns since 1601
    uint32_t opens = 0;                                             // file objects of it that have a handle
    ShareAccess share{};
    nue_file file = 0;                                              // of the host: opened when somebody reads or writes
    bool writable = false;
};

struct Entry { std::string name; bool directory; uint64_t size; int64_t creation, access, write; uint32_t attributes; };        // of a listing

// The host side of a file object.
struct OpenFile {
    std::shared_ptr<Node> node;
    uint32_t access = 0, options = 0, dismounts = 0;                // dismounts: of the volume when it was opened. Another number: the file is gone
    bool closed = false;                                            // no handle is left
    bool delete_on_close = false;
    bool listing = false;                                           // NtQueryDirectoryFile: what is left of the first call
    std::string mask;
    std::vector<Entry> entries;
    size_t next = 0;
};

struct Marks;

struct Volume {
    enum class Kind : uint8_t { Disc, Fatx, Raw };                  // Raw: the disk without a file system, `Partition0`
    Kind kind = Kind::Fatx;
    uint32_t number = 0;                                            // of the partition
    uint32_t device = 0;                                            // the body of its device object
    std::string folder;                                             // of the host, without a '/' at its end; of the raw one a file
    uint64_t start = 0, bytes = 0;                                  // on the disk
    uint32_t sector = 512;
    uint32_t dismounts = 0;
    std::map<std::string, std::weak_ptr<Node>> nodes;               // what is open, by path in lower case

    // Of a partition with files
    bool counted = false;
    uint64_t used = 0;                                              // clusters; space.cpp
    std::vector<uint8_t> superblock;                                // the first 4096 bytes, as whoever reads the volume itself finds them
    bool formatted = false;                                         // somebody wrote a new file system: raw.cpp
    std::shared_ptr<Marks> marks;
};

inline constexpr uint32_t kPartitions = 6;                          // Partition0 to Partition5
inline constexpr uint32_t kCluster = 16384;
inline constexpr uint32_t kFatxName = 42, kFatxPath = 250;

struct Drives {
    std::vector<std::unique_ptr<Volume>> volumes;                   // the disc, then the partitions by number
    Volume* of_device(uint32_t device) { for (const auto& v : volumes) if (v->device == device) return v.get(); return nullptr; }
    Volume& partition(uint32_t number) { return *volumes[number + 1]; }
};
void mount_drives(Kernel& k);

// ---- names.cpp: what a name may be on the console, and what it is on the host
bool good_name(std::string_view name);                              // FATX: 1 to 42 characters, none of `"*/:<>?\|`, not "." or ".."
NtStatus check_path(const Volume& v, std::string_view path);        // every part of it
std::string host_path(const Volume& v, std::string_view path);      // of NUE's virtual file system
bool console_name(const Volume& v, std::string_view host, std::string& name);       // false: the console cannot have such a file
std::string utf8(std::string_view latin1);
bool latin1(std::string_view utf8, std::string& out);               // false: a character has no place in it
std::string_view parent_of(std::string_view path);                  // "\" of "\File"
bool matches(std::string_view name, std::string_view mask);         // `*` and `?`, without regard to case. wildcards.cpp

// ---- nodes.cpp
// What has the path: the open one, or what the host has. kStatusObjectNameNotFound, kStatusObjectPathNotFound.
NtStatus node_at(Kernel& k, Volume& v, const std::string& path, std::shared_ptr<Node>& node);
NtStatus open_host_file(Node& node, bool create = false);           // so that node.file is there
void remember(Volume& v, const std::shared_ptr<Node>& node);        // among v.nodes
NtStatus set_size(Kernel& k, Node& node, uint64_t bytes);           // kStatusDiskFull
NtStatus remove(Kernel& k, Node& node);                             // from the disk. A directory must be empty
bool empty_directory(const Node& node);
int64_t console_date(int64_t unix_ms);                              // as FATX keeps it: every second second from 2000 on
int64_t rounded_date(int64_t date);
NtStatus status_of(nue_result result);

// ---- space.cpp: how full a partition is, in clusters of 16 KiB
inline uint64_t clusters(uint64_t bytes) { return (bytes + kCluster - 1) / kCluster; }
uint64_t all_clusters(const Volume& v);
uint64_t free_clusters(Kernel& k, Volume& v);
bool take_clusters(Kernel& k, Volume& v, uint64_t before, uint64_t after);      // false: there is no room for more
// A console with a larger disk, or a test with a small one. As many bytes as the title is told that the partition has.
void set_partition_bytes(Kernel& k, uint32_t number, uint64_t bytes);

// ---- raw.cpp: a volume without its files
NtStatus read_raw(Kernel& k, Volume& v, uint64_t offset, uint8_t* to, uint32_t bytes);
NtStatus write_raw(Kernel& k, Volume& v, uint64_t offset, const uint8_t* from, uint32_t bytes);
bool recognized(Kernel& k, Volume& v);                              // a file system is on it
uint32_t serial_number(Kernel& k, Volume& v);
void dismount(Kernel& k, Volume& v);                                // files that are open are gone for the title; a new file system is empty

}  // namespace nue::legacy::xbox::system::io
