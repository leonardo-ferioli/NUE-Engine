// The console's paths ("G:\Media\x.zip", relative ones, "\\?\") as paths of NUE's virtual file system.
#pragma once
#include "kernel/kernel.hpp"

namespace nue::legacy::xone::kernel {

struct Path {
    std::string host;                                       // for nue_vfs_* and nue_file_*
    std::string full;                                       // "G:\Media\x.zip", normalised
    bool writable = false, root = false;                    // root: the drive itself
    uint32_t error = 0;                                     // Win32; 0 when the path is good
    Path parent() const;
};
Path resolve_path(const std::string& guest);
inline Path resolve_path(const char16_t* guest) { return guest ? resolve_path(utf8(guest)) : resolve_path(std::string()); }
uint32_t error_from(nue_result result, uint32_t otherwise);

}  // namespace nue::legacy::xone::kernel
