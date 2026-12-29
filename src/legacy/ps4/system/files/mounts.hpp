// Which folder of the title is which place of NUE's virtual file system: SystemConfig::roots, and what is mounted while the title runs (save data).
//
//   if (int32_t error = add_mount("/savedata0", "user:saves/1/CUSA00000/slot/", true)) ...      0 or an errno
//   remove_mount("/savedata0");                                                                 kEBUSY while the title has something open in it
#pragma once
#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace nue::legacy::ps4::system {

// `host`: a path of NUE's virtual file system ("data:", "user:saves/a/") or a folder of this machine. A mount at the same place takes the place of the one
// before; what is open in that one stays open. The folder may not exist yet: it is made when something is first created in it.
int32_t add_mount(const std::string& guest, const std::string& host, bool writable);
int32_t remove_mount(const std::string& guest, bool even_if_in_use = false);           // kENOENT: nothing is mounted there

namespace files {

struct Mount {
    std::string guest, folded;           // "/app0"; empty for "/". The second one without capitals
    std::string host;                    // "data:", "user:download0/", "ps4-app0:": what a relative path is put behind
    bool writable = false;
    bool package = false;                // the console keeps it in a package, whose directories have records of another size
    std::string own_root, native;        // a native folder is a root of NUE's of its own ("ps4-app0"), because only roots ignore capitals. Else both are empty
    mutable std::atomic<int32_t> open{0};                                // descriptions of files that lie in it
};
using MountRef = std::shared_ptr<const Mount>;

std::string folded(std::string text);                                   // without capitals (A to Z: other letters are NUE's to compare)
MountRef mount_of(const std::string& folded_guest);                      // the longest that this path is in or at; null: none. It is ready to use
std::vector<std::string> mounts_below(const std::string& folded_guest);  // "" or "/a": the next name on the way to each mount below it

}  // namespace files
}  // namespace nue::legacy::ps4::system
