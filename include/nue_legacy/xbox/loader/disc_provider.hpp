// A disc image as a root of NUE's virtual file system, so that a title runs from the image and nobody extracts anything:
//
//   if (NUE_FAILED(loader::mount_image("disc", "data:game.iso", &error))) ...
//   config.disc = "disc:";                                         // system::SystemConfig
//
// Files are read only. Names match without case, as on the console. Any number of threads may read at once: a read goes straight to the image.
#pragma once
#include "nue/storage.h"
#include "nue_legacy/xbox/loader/xdvdfs.hpp"

#include <memory>

namespace nue::legacy::xbox::loader {

// `name` is the mount's, for nue_vfs_unmount(root, name). The disc lives until it is unmounted and its last file is closed. Flags: NUE_MOUNT_APPEND, or none.
nue_result mount_disc(const char* root, const char* name, std::shared_ptr<const Disc> disc, nue_mount_flags flags = 0);
// Opens the image and mounts it under its own path. NUE_ERR_NOT_FOUND: there is no such file. NUE_ERR_CORRUPT: it is no disc, or a damaged one, and `error` says why.
nue_result mount_image(const char* root, const std::string& image, std::string* error = nullptr, nue_mount_flags flags = 0);

}  // namespace nue::legacy::xbox::loader
