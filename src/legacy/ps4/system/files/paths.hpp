// Where a path of the title leads, and what is there.
#pragma once
#include "files/mounts.hpp"
#include "files/types.hpp"

#include <cstdint>
#include <functional>
#include <string>

namespace nue::legacy::ps4::system::files {

struct Place {
    std::string guest;                   // "/app0/data/a.bin": from the top, without "." and ".."; the top itself is "/"
    std::string host;                    // the same for NUE's virtual file system. Empty: it lies in no mount
    MountRef mount;                      // null: it lies in none
    bool is_mount = false;               // it is where something is mounted
    bool impossible = false;             // this machine has no file of such a name
    bool must_be_directory = false;      // it was written with a / at its end
};

// 0, or an errno: kEFAULT for null, kENOENT for "", kENAMETOOLONG. A relative path begins at `from`, a place's `guest`; without it at /app0.
int32_t find_place(const char* path, Place& out, const std::string& from = {});
Place place_of(const std::string& guest);                                // of a path that find_place has cleaned
std::string parent_of(const std::string& guest);                         // "/app0" of "/app0/a"; "/" of "/app0" and of "/"
std::string child_of(const std::string& guest, const std::string& name);
bool same_file(const std::string& a, const std::string& b);              // two `guest`s: names ignore capitals

enum class Kind : uint8_t { None, File, Directory, Device };
struct Info {
    Kind kind = Kind::None;
    uint64_t size = 0;
    int64_t modified_ms = 0;             // since 1970
    bool read_only = false;              // chmod took the right to write away
};
int32_t look(const Place& place, Info& out);                             // 0, kENOENT, or kENOTDIR: what should be a folder on the way is a file

struct Entry { std::string name; Kind kind = Kind::None; };
void list(const Place& place, const std::function<void(const Entry&)>& entry);     // what is in a directory, without "." and ".."

uint32_t inode_of(const std::string& guest);                             // the same for every way to write a path, and never 0
void fill(Stat& out, const Place& place, const Info& info);

bool writable(const Place& place);                                       // its mount allows it
int32_t parent_for_new(const Place& place);                              // 0 when something can be made there: the folder exists, and may be written in

}  // namespace nue::legacy::ps4::system::files
