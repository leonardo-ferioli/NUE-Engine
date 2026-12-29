// What is there, what may be done with it, and changing that: stat, access, chmod, utimes, truncate, statfs, pathconf.
#include "files/descriptors.hpp"
#include "files/events.hpp"
#include "files/functions.hpp"
#include "files/host.hpp"
#include "threads/pthread.hpp"

#include "nue/core.h"

#include <algorithm>
#include <cstring>

namespace nue::legacy::ps4::system::files {
namespace {

// Finds the place and what is there; 0 or an errno.
int32_t find(const char* path, Place& p, Info& there) {
    checkpoint(self());
    const int32_t error = find_place(path, p);
    return error ? error : look(p, there);
}

int64_t stat_path(const char* path, Stat* out) {
    if (!out) return -kEFAULT;
    Place p;
    Info there;
    if (const int32_t error = find(path, p, there)) return -error;
    fill(*out, p, there);
    return 0;
}
int64_t stat_number(int32_t d, Stat* out) {
    checkpoint(self());
    const FileRef file = descriptors().get(d);
    if (!file) return -kEBADF;
    return out ? file->stat(*out) : -kEFAULT;
}

int64_t may(const char* path, int32_t mode) {
    Place p;
    Info there;
    if (mode & ~(kMayRead | kMayWrite | kMayExecute)) return -kEINVAL;
    if (const int32_t error = find(path, p, there)) return -error;
    Stat s;
    fill(s, p, there);
    if (mode & kMayWrite) {
        if (there.kind != Kind::Device && !writable(p)) return -kEROFS;
        if (!(s.mode & 0200)) return -kEACCES;
    }
    return (mode & kMayExecute) && !(s.mode & 0111) ? -kEACCES : 0;
}

int64_t reachable(const char* path) {                                    // whatever is wrong, the answer is that nothing is there
    if (!path || path[0] != '/') return -kENOENT;
    Place p;
    Info there;
    return find(path, p, there) ? -kENOENT : 0;
}

int64_t set_size(const char* path, int64_t size) {
    if (size < 0) return -kEINVAL;
    Place p;
    Info there;
    if (const int32_t error = find(path, p, there)) return -error;
    if (there.kind == Kind::Directory) return -kEISDIR;
    if (there.kind == Kind::Device) return -kEINVAL;
    if (!writable(p)) return -kEROFS;
    if (there.read_only) return -kEACCES;
    const Opened opened = open_regular(p, there, kWriteOnly);
    return opened.file ? opened.file->truncate(size) : -opened.error;
}

// Of the mode only the owner's right to write is kept, and only for files: with everything else a title gives itself what it has anyway.
int64_t set_mode(const Place& p, const Info& there, uint32_t mode) {
    if (there.kind == Kind::Device) return -kEINVAL;
    if (!writable(p)) return -kEROFS;
    const bool read_only = !(mode & 0200);
    const int32_t error = there.kind != Kind::File || read_only == there.read_only ? 0 : set_read_only(p, read_only);
    if (!error) changed(p.guest, kNoteAttributes);
    return -error;
}
int64_t set_mode(const char* path, uint32_t mode) {
    Place p;
    Info there;
    if (const int32_t error = find(path, p, there)) return -error;
    return set_mode(p, there, mode);
}

// `times`: of the last reading, which is not kept, and of the last change. Null: now.
int64_t set_time(const Place& p, const Info& there, const Timeval* times) {
    int64_t modified = nue_time_unix_ms() * 1'000'000;
    if (times) {
        for (int i = 0; i < 2; ++i) if (times[i].microseconds < 0 || times[i].microseconds >= 1'000'000) return -kEINVAL;
        constexpr int64_t kFirst = -2'000'000'000, kLast = 4'000'000'000;                     // 1906 and 2096: every clock of files here reaches so far
        modified = std::clamp(times[1].seconds, kFirst, kLast) * 1'000'000'000 + times[1].microseconds * 1000;
    }
    if (there.kind == Kind::Device) return -kEINVAL;
    if (!writable(p)) return -kEROFS;
    if (there.kind == Kind::Directory && p.is_mount) return 0;           // its folder may not have been made yet
    const int32_t error = set_times(p, modified);
    if (!error) changed(p.guest, kNoteAttributes);
    return -error;
}
int64_t set_time(const char* path, const Timeval* times) {
    Place p;
    Info there;
    if (const int32_t error = find(path, p, there)) return -error;
    return set_time(p, there, times);
}

// The place a descriptor was opened at, if it is a file or a directory and still there.
int32_t place_behind(int32_t d, Place& p, Info& there) {
    checkpoint(self());
    const FileRef file = descriptors().get(d);
    if (!file) return kEBADF;
    if (file->foreign()) return kEINVAL;
    p = place_of(file->guest());
    return look(p, there);
}
int64_t set_mode(int32_t d, uint32_t mode) {
    Place p;
    Info there;
    if (const int32_t error = place_behind(d, p, there)) return -error;
    return set_mode(p, there, mode);
}
int64_t set_time(int32_t d, const Timeval* times) {
    Place p;
    Info there;
    if (const int32_t error = place_behind(d, p, there)) return -error;
    return set_time(p, there, times);
}

template <size_t N> void put_text(char (&to)[N], const std::string& text) {
    std::memset(to, 0, N);
    std::memcpy(to, text.data(), std::min(text.size(), N - 1));
}
int64_t describe(const Place& p, FileSystemStat* out) {
    if (!out) return -kEFAULT;
    constexpr uint64_t kUnit = 32768;
    *out = FileSystemStat{};
    out->version = kFileSystemStatVersion;
    out->flags = kMountLocal | (writable(p) ? 0 : kMountReadOnly);
    out->block_size = kUnit;
    out->transfer_size = 65536;
    if (Room now; room(p, now)) {
        out->blocks = now.total / kUnit;
        if (writable(p)) {                                               // nothing is free where nothing can be written
            out->free_blocks = now.free / kUnit;
            out->available_blocks = int64_t(out->free_blocks);
        }
    }
    out->name_max = uint32_t(kMaxName);
    const std::string where = p.mount && !p.mount->guest.empty() ? p.mount->guest : "/";
    out->id[0] = int32_t(inode_of(where));
    put_text(out->type_name, p.mount && p.mount->package ? "pfs" : "ufs");
    put_text(out->mounted_from, where);
    put_text(out->mounted_on, where);
    return 0;
}

// Numbers of FreeBSD's sys/unistd.h (_PC_...), limits as the console tells them.
int64_t limit(int32_t name) {
    switch (name) {
    case 1: return 32767;                                                // links of a file
    case 2: case 3: case 4: return 255;                                  // a line of a terminal, of its input, a name
    case 5: return kMaxPath;
    case 6: return 512;                                                  // written into a pipe in one piece
    case 7: case 8: return 1;                                            // only the system gives files away; long names are errors
    case 9: return 0xFF;                                                 // the character that is none
    case 12: return 64;                                                  // bits of a file's size
    case 10: case 14: case 15: case 16: case 17: return 4096;            // units of transfer
    case 18: return kMaxPath;                                            // what a link leads to
    case 21: return 512;                                                 // the smallest hole
    default: return -kEINVAL;
    }
}

}  // namespace

int32_t sceKernelStat(const char* path, Stat* out) { return kernel(stat_path(path, out)); }
int32_t sceKernelFstat(int32_t d, Stat* out) { return kernel(stat_number(d, out)); }
int32_t sceKernelCheckReachability(const char* path) { return kernel(reachable(path)); }
int32_t sceKernelTruncate(const char* path, int64_t size) { return kernel(set_size(path, size)); }
int32_t sceKernelChmod(const char* path, uint32_t mode) { return kernel(set_mode(path, mode)); }
int32_t sceKernelFchmod(int32_t d, uint32_t mode) { return kernel(set_mode(d, mode)); }
int32_t sceKernelUtimes(const char* path, const Timeval* times) { return kernel(set_time(path, times)); }
int32_t sceKernelFutimes(int32_t d, const Timeval* times) { return kernel(set_time(d, times)); }
int32_t stat(const char* path, Stat* out) { return posix(stat_path(path, out)); }
int32_t fstat(int32_t d, Stat* out) { return posix(stat_number(d, out)); }
int32_t access(const char* path, int32_t mode) { return posix(may(path, mode)); }
int32_t truncate(const char* path, int64_t size) { return posix(set_size(path, size)); }
int32_t chmod(const char* path, uint32_t mode) { return posix(set_mode(path, mode)); }
int32_t fchmod(int32_t d, uint32_t mode) { return posix(set_mode(d, mode)); }
int32_t utimes(const char* path, const Timeval* times) { return posix(set_time(path, times)); }
int32_t futimes(int32_t d, const Timeval* times) { return posix(set_time(d, times)); }

int32_t statfs(const char* path, FileSystemStat* out) {
    Place p;
    Info there;
    if (const int32_t error = find(path, p, there)) return posix(-error);
    return posix(describe(p, out));
}
int32_t fstatfs(int32_t d, FileSystemStat* out) {
    checkpoint(self());
    const FileRef file = descriptors().get(d);
    if (!file) return posix(-kEBADF);
    return posix(file->foreign() ? -kEINVAL : describe(place_of(file->guest()), out));
}
int64_t pathconf(const char* path, int32_t name) {
    Place p;
    Info there;
    if (const int32_t error = find(path, p, there)) return posix_count(-error);
    return posix_count(limit(name));
}
int64_t fpathconf(int32_t d, int32_t name) { return posix_count(descriptors().get(d) ? limit(name) : -kEBADF); }

}  // namespace nue::legacy::ps4::system::files
