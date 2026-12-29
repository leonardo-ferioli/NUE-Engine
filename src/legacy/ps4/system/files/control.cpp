// What is asked of a descriptor besides its contents: fcntl, dup, isatty, ioctl.
#include "files/descriptors.hpp"
#include "files/functions.hpp"
#include "threads/pthread.hpp"

#include "nue/core.h"

#include <algorithm>
#include <cstdio>
#include <mutex>
#include <set>
#include <string>

namespace nue::legacy::ps4::system::files {
namespace {

constexpr int32_t kChangeable = kNonBlock | kAppend | 0x40 /* O_ASYNC */ | kSync | kDirect;       // what F_SETFL changes of the flags of open

// Record locks belong to a process, and there is one: they never meet another's. What is wrong with the question is said all the same.
int64_t record_lock(const File& file, int32_t command, RecordLock* lock) {
    if (!lock) return -kEFAULT;
    if (file.foreign()) return -kEBADF;
    if (lock->type != kReadLock && lock->type != kNoLock && lock->type != kWriteLock) return -kEINVAL;
    if (lock->whence < kFromStart || lock->whence > kFromEnd) return -kEINVAL;
    if (command == kGetLock || command == kOldGetLock) {
        if (lock->type == kNoLock) return -kEINVAL;
        lock->type = kNoLock;
        return 0;
    }
    if (lock->type == kReadLock && !file.readable()) return -kEBADF;
    if (lock->type == kWriteLock && !file.writable()) return -kEBADF;
    return 0;
}

int64_t control(int32_t d, int32_t command, int64_t argument) {
    checkpoint(self());
    const FileRef file = descriptors().get(d);
    if (!file) return -kEBADF;
    const int32_t number = int32_t(argument);
    switch (command) {
    case kDuplicate: case kDuplicateCloseOnExec:
        if (number < 0 || number >= kMaxDescriptors) return -kEINVAL;
        return descriptors().add(file, number, command == kDuplicateCloseOnExec);
    case kDuplicateTo: case kDuplicateToCloseOnExec:
        return number == d ? d : descriptors().put(file, number, command == kDuplicateToCloseOnExec);
    case kGetDescriptorFlags: return descriptors().close_on_exec(d);
    case kSetDescriptorFlags: return descriptors().set_close_on_exec(d, (number & 1) != 0);
    case kGetFlags: return file->flags();
    case kSetFlags: {
        const int32_t now = file->flags();
        return now < 0 ? now : file->set_flags((now & ~kChangeable) | (number & kChangeable));
    }
    case kGetLock: case kSetLock: case kSetLockWait: case kOldGetLock: case kOldSetLock: case kOldSetLockWait:
        return record_lock(*file, command, reinterpret_cast<RecordLock*>(static_cast<uintptr_t>(argument)));
    case kReadAhead: case kDarwinReadAhead: return file->foreign() ? -kEBADF : 0;             // the machine reads ahead as it likes
    case kGetOwner: case kSetOwner: return -kENOTTY;                     // of signals about input, which only terminals and sockets have
    default: return -kEINVAL;
    }
}

int64_t request(int32_t d, uint32_t number, void* argument) {
    checkpoint(self());
    const FileRef file = descriptors().get(d);
    if (!file) return -kEBADF;
    if (number == kSetCloseOnExec || number == kClearCloseOnExec) return descriptors().set_close_on_exec(d, number == kSetCloseOnExec);
    if (!argument) return -kEFAULT;
    const int64_t result = file->request(number, argument);
    if (result != -kENOTTY) return result;
    const bool is_file = !file->foreign() && !file->terminal() && !file->directory() && file->guest().compare(0, 5, "/dev/");
    if (is_file && (number == kSetNonBlock || number == kSetAsynchronous)) return 0;          // reading a file never waits
    if (is_file && number == kBytesToRead) {
        Stat s;
        const int64_t at = file->seek(0, kFromHere);
        if (at < 0 || file->stat(s) < 0) return -kEIO;
        *static_cast<int32_t*>(argument) = int32_t(std::min<int64_t>(std::max<int64_t>(s.size - at, 0), INT32_MAX));
        return 0;
    }
    char text[96];
    std::snprintf(text, sizeof text, "ioctl %08x of %s", unsigned(number), file->foreign() ? "a socket" : file->guest().c_str());
    log_once(text);
    return -kENOTTY;
}

}  // namespace

void log_once(const std::string& what) {
    static std::mutex mutex;
    static auto* said = new std::set<std::string>;
    {
        std::lock_guard lock(mutex);
        if (!said->insert(what).second) return;
    }
    NUE_LOGW("ps4", "libkernel: %s: not implemented", what.c_str());
}

int32_t sceKernelFcntl(int32_t d, int32_t command, int64_t argument) { return kernel(control(d, command, argument)); }
int32_t sceKernelDup(int32_t d) { return kernel(control(d, kDuplicate, 0)); }
int32_t sceKernelDup2(int32_t d, int32_t to) { return kernel(control(d, kDuplicateTo, to)); }
int32_t fcntl(int32_t d, int32_t command, int64_t argument) { return posix(control(d, command, argument)); }
int32_t dup(int32_t d) { return posix(control(d, kDuplicate, 0)); }
int32_t dup2(int32_t d, int32_t to) { return posix(control(d, kDuplicateTo, to)); }
int32_t ioctl(int32_t d, uint64_t number, void* argument) { return posix(request(d, uint32_t(number), argument)); }

int32_t isatty(int32_t d) {                                              // 1 or 0, and errno says why not
    const FileRef file = descriptors().get(d);
    if (file && file->terminal()) return 1;
    services().set_errno(file ? kENOTTY : kEBADF);
    return 0;
}

int32_t sceKernelSetFsstParam(int32_t, uint64_t) { return 0; }

}  // namespace nue::legacy::ps4::system::files
