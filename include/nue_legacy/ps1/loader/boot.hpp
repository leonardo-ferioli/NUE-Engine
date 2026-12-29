// From a disc to the program it starts with, as the console finds it: SYSTEM.CNF names a file, and without SYSTEM.CNF it is PSX.EXE.
#pragma once

#include "nue_legacy/disc/iso9660.hpp"
#include "nue_legacy/ps1/loader/exe.hpp"

#include <string>
#include <vector>

namespace nue::legacy::ps1 {

// "cdrom:\\DATA\\A.BIN;1" -> "DATA/A.BIN;1": what the kernel's file functions are given, as a path of the file system (disc::FileSystem). A name without a device is one already.
std::string disc_path(const std::string& path);

struct BootFile {
    SystemCnf cnf;                                                   // its defaults when the disc has no SYSTEM.CNF
    std::string path;                                                // on the disc: "SLUS_123.45;1"
    std::vector<uint8_t> bytes;                                      // the whole file, for parse_exe
};
// False with a message when the file that the disc names is not there or cannot be read. Whether it is a program is parse_exe's to say.
bool read_boot_file(const disc::FileSystem& files, BootFile* out, std::string* error);

}  // namespace nue::legacy::ps1
