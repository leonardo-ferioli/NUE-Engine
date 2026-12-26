// Internal VFS declarations shared between vfs.cpp (paths, mounts, files) and vfs_io.cpp (async reads, manifests, import).
#pragma once

#include "internal/core_internal.h"
#include "internal/os_util.h"

#include <atomic>
#include <memory>
#include <mutex>
#include <string>

namespace nuei {

// A mounted nue_vfs_provider_ops. The mount and every open file hold a reference; the last one to go releases it.
struct Provider {
    nue_vfs_provider_ops ops{};
    void* userdata = nullptr;
    std::string name;
    ~Provider() { if (ops.release) ops.release(userdata); }
};

struct FileObj {
    OsHandle handle = kBadOsHandle;
    std::shared_ptr<Provider> provider;   // when set, `handle` is unused
    void* provider_file = nullptr;
    uint64_t provider_size = 0;
    nue_open_flags flags = 0;
    std::string native_path;
    std::mutex pos_mutex;          // serialises sequential read/write/seek
    uint64_t pos = 0;
    FileObj() = default;
    FileObj(const FileObj&) = delete;
    FileObj& operator=(const FileObj&) = delete;
    ~FileObj() { if (provider) provider->ops.close(provider->userdata, provider_file); else os_file_close(handle); }

    nue_result read_at(uint64_t offset, void* buffer, size_t size, size_t* got) {
        if (!provider) return os_file_read_at(handle, offset, buffer, size, got);
        *got = 0;
        if (offset >= provider_size || !size) return NUE_OK;
        if (size > provider_size - offset) size = size_t(provider_size - offset);
        return provider->ops.read_at(provider->userdata, provider_file, offset, buffer, size, got);
    }
    nue_result size(uint64_t* out) const {
        if (!provider) return os_file_size(handle, out);
        *out = provider_size;
        return NUE_OK;
    }
};

std::shared_ptr<FileObj> file_from_id(nue_file id);

// "root:rel/path" -> root (lower case) and normalised relative path. Returns false for native paths (no root prefix).
bool split_root(const std::string& path, std::string* root, std::string* rel);
// Normalise separators/dots of the relative part; false if it climbs above the root.
bool normalize_relative(const std::string& rel, std::string* out);

// Where a path that exists is: a native path, or a name inside a provider.
struct Location {
    std::string native;
    std::shared_ptr<Provider> provider;
    std::string rel;
};
nue_result locate(const std::string& path, Location* out);
nue_result stat_location(const Location& at, nue_stat* out);
// Opens an existing file for reading into `out` (which must be fresh).
nue_result open_location(const Location& at, nue_open_flags flags, FileObj* out);

// Resolve a VFS or native path. See nue_vfs_resolve.
nue_result resolve_path(const std::string& path, bool for_write, std::string* native_out);

// Join a native directory and a '/'-separated relative path.
std::string native_join(const std::string& base, const std::string& rel);

}  // namespace nuei
