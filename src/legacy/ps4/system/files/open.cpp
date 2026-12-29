// Opening and closing.
#include "files/descriptors.hpp"
#include "files/devices.hpp"
#include "files/events.hpp"
#include "files/functions.hpp"
#include "threads/pthread.hpp"

#include "nue/core.h"

namespace nue::legacy::ps4::system::files {
namespace {

Opened open_place(const Place& p, int32_t flags) {
    const bool writes = (flags & kAccessMask) != kReadOnly;
    Info there;
    const int32_t error = look(p, there);
    if (error && (error != kENOENT || !(flags & kCreate))) return {nullptr, error};
    if (!error && (flags & kCreate) && (flags & kExclusive)) return {nullptr, kEEXIST};
    switch (there.kind) {
    case Kind::Device: return open_device(p.guest, flags & (kAccessMask | kNonBlock));
    case Kind::Directory:
        if (writes || (flags & kTruncate)) return {nullptr, kEISDIR};
        return open_directory(p, flags);
    case Kind::File: {
        if (flags & kDirectoryOnly) return {nullptr, kENOTDIR};
        if (writes && !writable(p)) return {nullptr, kEROFS};
        if (writes && there.read_only) return {nullptr, kEACCES};
        Opened opened = open_regular(p, there, flags);
        if (!opened.error && (flags & kTruncate)) changed(p.guest, kNoteAttributes);
        return opened;
    }
    case Kind::None: break;
    }
    if (p.must_be_directory) return {nullptr, kENOENT};                  // open does not make directories
    if (const int32_t refused = parent_for_new(p)) return {nullptr, refused};
    Opened opened = open_regular(p, there, flags);
    if (!opened.error) changed_in_folder(p.guest, kNoteWrite);
    return opened;
}

// The mode of a new file is not kept: every file may be read, and written in when its mount allows it. chmod can take the second away.
int64_t open_path(const char* path, int32_t flags, const std::string& from) {
    cancellation_point(self());
    if ((flags & kAccessMask) == kAccessMask) return -kEINVAL;
    if ((flags & kTruncate) && (flags & kAccessMask) == kReadOnly) return -kEINVAL;
    Place p;
    int32_t error = find_place(path, p, from);
    if (error) return -error;
    Opened opened = open_place(p, flags);
    if (opened.error) {
        if (!p.guest.compare(0, 5, "/dev/")) log_once("the device " + p.guest);
        NUE_LOGD("ps4", "open %s (flags %x): errno %d", p.guest.c_str(), unsigned(flags), opened.error);
        return -opened.error;
    }
    if (flags & (kSharedLock | kExclusiveLock)) {
        const int64_t locked = lock_file(opened.file, (flags & kExclusiveLock ? kLockExclusive : kLockShared) | (flags & kNonBlock ? kLockNonBlock : 0));
        if (locked < 0) return locked;
    }
    return descriptors().add(std::move(opened.file), 3, (flags & kCloseOnExec) != 0);
}

int64_t close_number(int32_t d) {
    cancellation_point(self());
    return descriptors().close(d);
}

}  // namespace

int32_t sceKernelOpen(const char* path, int32_t flags, uint32_t) { return kernel(open_path(path, flags, {})); }
int32_t sceKernelClose(int32_t d) { return kernel(close_number(d)); }
int32_t open(const char* path, int32_t flags, uint32_t) { return posix(open_path(path, flags, {})); }
int32_t creat(const char* path, uint32_t) { return posix(open_path(path, kWriteOnly | kCreate | kTruncate, {})); }
int32_t close(int32_t d) { return posix(close_number(d)); }

int32_t openat(int32_t folder, const char* path, int32_t flags, uint32_t) {
    if (folder == kWorkingDirectory || (path && path[0] == '/')) return posix(open_path(path, flags, {}));
    const FileRef file = descriptors().get(folder);
    if (!file) return posix(-kEBADF);
    if (!file->directory()) return posix(-kENOTDIR);
    return posix(open_path(path, flags, file->guest()));
}

}  // namespace nue::legacy::ps4::system::files
