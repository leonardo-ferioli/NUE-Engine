// system/files: descriptors, directories, stat, asynchronous operations, paths of the guest. Package ps4-kernel-files. The functions are in functions.hpp and
// the files it names; here are the tables that images are linked against, and what other parts of the console reach through Services.
#include "files/descriptors.hpp"
#include "files/events.hpp"
#include "files/functions.hpp"
#include "files/mounts.hpp"
#include "module.hpp"

#include "nue/core.h"

#include <cstddef>
#include <iterator>

namespace nue::legacy::ps4::system {
namespace files {
namespace {

const char kMode[] = "the mode of a new file is not kept: chmod can make it read-only afterwards";
const char kTimes[] = "the time of the last change; that of the last reading is not kept";
const char kRights[] = "only the owner's right to write is kept, and only for files";
const char kWaits[] = "sockets are asked in turn while several are waited for";
const char kParameters[] = "how many work at once is SystemConfig::io_threads";
#define NAMED(name, function) NUE_PS4_EXPORT_AS(name, function, Done, "")

const Export kKernel[] = {
    // descriptors
    NUE_PS4_EXPORT_NOTE(sceKernelOpen, kMode), NUE_PS4_EXPORT(sceKernelClose), NUE_PS4_EXPORT(sceKernelRead), NUE_PS4_EXPORT(sceKernelWrite),
    NUE_PS4_EXPORT(sceKernelPread), NUE_PS4_EXPORT(sceKernelPwrite), NUE_PS4_EXPORT(sceKernelReadv), NUE_PS4_EXPORT(sceKernelWritev),
    NUE_PS4_EXPORT(sceKernelPreadv), NUE_PS4_EXPORT(sceKernelPwritev), NUE_PS4_EXPORT(sceKernelLseek), NUE_PS4_EXPORT(sceKernelFtruncate),
    NUE_PS4_EXPORT(sceKernelFsync), NAMED("sceKernelFdatasync", sceKernelFsync), NUE_PS4_EXPORT(sceKernelSync), NUE_PS4_EXPORT(sceKernelFcntl),
    NUE_PS4_EXPORT(sceKernelDup), NUE_PS4_EXPORT(sceKernelDup2), NUE_PS4_EXPORT(sceKernelFlock),
    // directories, names
    NUE_PS4_EXPORT(sceKernelGetdents), NUE_PS4_EXPORT(sceKernelGetdirentries), NUE_PS4_EXPORT(sceKernelMkdir), NUE_PS4_EXPORT(sceKernelRmdir),
    NUE_PS4_EXPORT(sceKernelUnlink), NUE_PS4_EXPORT(sceKernelRename),
    // what is there
    NUE_PS4_EXPORT(sceKernelStat), NUE_PS4_EXPORT(sceKernelFstat), NUE_PS4_EXPORT(sceKernelCheckReachability), NUE_PS4_EXPORT(sceKernelTruncate),
    NUE_PS4_EXPORT_NOTE(sceKernelChmod, kRights), NUE_PS4_EXPORT_NOTE(sceKernelFchmod, kRights), NUE_PS4_EXPORT_NOTE(sceKernelUtimes, kTimes),
    NUE_PS4_EXPORT_NOTE(sceKernelFutimes, kTimes),
    NUE_PS4_ACCEPTED(sceKernelSetFsstParam, "the console's thread that checks what is written has none beside it here"),
    // asynchronous
    NUE_PS4_ACCEPTED(sceKernelAioInitializeImpl, kParameters), NUE_PS4_ACCEPTED(sceKernelAioInitializeParam, kParameters),
    NUE_PS4_ACCEPTED(sceKernelAioSetParam, kParameters), NUE_PS4_EXPORT(sceKernelAioSubmitReadCommands), NUE_PS4_EXPORT(sceKernelAioSubmitReadCommandsMultiple),
    NUE_PS4_EXPORT(sceKernelAioSubmitWriteCommands), NUE_PS4_EXPORT(sceKernelAioSubmitWriteCommandsMultiple), NUE_PS4_EXPORT(sceKernelAioPollRequest),
    NUE_PS4_EXPORT(sceKernelAioPollRequests), NUE_PS4_EXPORT(sceKernelAioWaitRequest), NUE_PS4_EXPORT(sceKernelAioWaitRequests),
    NUE_PS4_EXPORT(sceKernelAioCancelRequest), NUE_PS4_EXPORT(sceKernelAioCancelRequests), NUE_PS4_EXPORT(sceKernelAioDeleteRequest),
    NUE_PS4_EXPORT(sceKernelAioDeleteRequests),
    // what the system and its tools have for themselves, and files that take part of their blocks: named, so that a title that asks for one says which
    NUE_PS4_MISSING("sceKernelOpenInternal"), NUE_PS4_MISSING("sceKernelLwfsAllocateBlock"), NUE_PS4_MISSING("sceKernelLwfsLseek"),
    NUE_PS4_MISSING("sceKernelLwfsSetAttribute"), NUE_PS4_MISSING("sceKernelLwfsTrimBlock"), NUE_PS4_MISSING("sceKernelLwfsWrite"),
};
const Export kPosix[] = {
    NUE_PS4_EXPORT_NOTE(open, kMode), NUE_PS4_EXPORT_NOTE(openat, kMode), NUE_PS4_EXPORT_NOTE(creat, kMode), NUE_PS4_EXPORT(close), NUE_PS4_EXPORT(read),
    NUE_PS4_EXPORT(write), NUE_PS4_EXPORT(pread), NUE_PS4_EXPORT(pwrite), NUE_PS4_EXPORT(readv), NUE_PS4_EXPORT(writev), NUE_PS4_EXPORT(preadv),
    NUE_PS4_EXPORT(pwritev), NUE_PS4_EXPORT(lseek), NUE_PS4_EXPORT(ftruncate), NUE_PS4_EXPORT(fsync), NAMED("fdatasync", fsync), NUE_PS4_EXPORT(sync),
    NUE_PS4_EXPORT(fcntl), NUE_PS4_EXPORT(dup), NUE_PS4_EXPORT(dup2), NUE_PS4_EXPORT(isatty),
    NUE_PS4_EXPORT_NOTE(ioctl, "of a file, a socket's waiting, and the random numbers of /dev/rng"), NUE_PS4_EXPORT(flock), NUE_PS4_EXPORT_NOTE(poll, kWaits),
    NUE_PS4_EXPORT_NOTE(select, kWaits), NUE_PS4_EXPORT_NOTE(pselect, "the set of signals is not looked at"), NUE_PS4_EXPORT(getdents),
    NUE_PS4_EXPORT(getdirentries), NUE_PS4_EXPORT(mkdir), NUE_PS4_EXPORT(rmdir), NUE_PS4_EXPORT(unlink), NUE_PS4_EXPORT(rename),
    NUE_PS4_ACCEPTED(chdir, "refused, as the console does"), NUE_PS4_EXPORT(stat), NAMED("lstat", stat), NUE_PS4_EXPORT(fstat), NUE_PS4_EXPORT(access),
    NUE_PS4_EXPORT(truncate), NUE_PS4_EXPORT_NOTE(chmod, kRights), NUE_PS4_EXPORT_NOTE(fchmod, kRights), NUE_PS4_EXPORT_NOTE(utimes, kTimes),
    NUE_PS4_EXPORT_NOTE(futimes, kTimes), NUE_PS4_EXPORT_NOTE(statfs, "the names of the file systems are made up"),
    NUE_PS4_EXPORT_NOTE(fstatfs, "the names of the file systems are made up"), NUE_PS4_EXPORT(pathconf), NUE_PS4_EXPORT(fpathconf),
    // the same under the names that the C library uses inside
    NUE_PS4_EXPORT_AS("_open", open, Done, kMode), NUE_PS4_EXPORT_AS("_openat", openat, Done, kMode), NAMED("_close", close), NAMED("_read", read),
    NAMED("_write", write), NAMED("_readv", readv), NAMED("_writev", writev), NAMED("_fstat", fstat), NAMED("_fcntl", fcntl), NAMED("_dup2", dup2),
    NAMED("_getdirentries", getdirentries), NAMED("_fpathconf", fpathconf), NAMED("_fstatfs", fstatfs), NAMED("_ioctl", ioctl),
    // pipes, links between files, owners, the console's own mounts: nothing here has them
    NUE_PS4_MISSING("pipe"), NUE_PS4_MISSING("getcwd"), NUE_PS4_MISSING("fchdir"), NUE_PS4_MISSING("link"), NUE_PS4_MISSING("symlink"),
    NUE_PS4_MISSING("readlink"), NUE_PS4_MISSING("unlinkat"), NUE_PS4_MISSING("renameat"), NUE_PS4_MISSING("lutimes"), NUE_PS4_MISSING("chflags"),
    NUE_PS4_MISSING("fchflags"), NUE_PS4_MISSING("lchflags"), NUE_PS4_MISSING("chown"), NUE_PS4_MISSING("fchown"), NUE_PS4_MISSING("lchown"),
    NUE_PS4_MISSING("umask"), NUE_PS4_MISSING("getmntinfo"), NUE_PS4_MISSING("getfsstat"), NUE_PS4_MISSING("nmount"), NUE_PS4_MISSING("unmount"),
};
// What a library of the same module with a purpose of its own has of these.
const Export kSmall[] = {NUE_PS4_EXPORT(access), NUE_PS4_ACCEPTED(chdir, "refused, as the console does"), NAMED("lstat", stat), NUE_PS4_MISSING("pipe")};

template <size_t N> void add(const char* library, const Export (&table)[N]) { add_library(library, "libkernel", table, N); }

bool resolve_path(const char* path, bool for_writing, std::string& out) {
    Place p;
    if (find_place(path, p) || !p.mount || p.impossible || (for_writing && !p.mount->writable)) return false;
    out = p.host;
    return true;
}

}  // namespace
}  // namespace files

void add_files(Services& s) {
    using namespace files;
    for (const GuestRoot& root : system_configuration().roots) {
        const int32_t error = add_mount(root.guest, root.host, root.writable);
        if (error) NUE_LOGE("ps4", "the root %s cannot be %s: errno %d", root.guest.c_str(), root.host.c_str(), error);
    }
    add("libkernel", kKernel);
    add("libkernel", kPosix);
    add("libkernel_unity", kKernel);
    add("libkernel_unity", kPosix);
    add("libScePosix", kPosix);
    add("libkernel_psmkit", kSmall);
    connect_events();
    s.resolve_path = &files::resolve_path;
    s.add_descriptor = &files::add_descriptor;
    s.find_descriptor = &files::find_descriptor;
    s.remove_descriptor = &files::remove_descriptor;
}

}  // namespace nue::legacy::ps4::system
