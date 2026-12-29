// Making, removing and renaming.
#include "files/events.hpp"
#include "files/functions.hpp"
#include "files/host.hpp"
#include "threads/pthread.hpp"

#include "nue/core.h"
#include "nue/storage.h"

namespace nue::legacy::ps4::system::files {
namespace {

int32_t result_of(nue_result r) { return r < 0 ? errno_of(r) : 0; }

// The same, and event queues hear of it: the file itself, and the folder that has one name more or less.
int32_t result_of(nue_result r, const Place& p, uint32_t itself, uint32_t folder) {
    if (r < 0) return errno_of(r);
    if (itself) changed(p.guest, itself);
    changed_in_folder(p.guest, folder);
    return 0;
}

bool is_empty(const Place& folder) {
    bool empty = true;
    list(folder, [&](const Entry&) { empty = false; });
    return empty;
}

// Each answers 0 or an errno.
int32_t make_folder(const char* path) {
    checkpoint(self());
    Place p;
    if (const int32_t error = find_place(path, p)) return error;
    p.must_be_directory = false;                                         // "new/" is one that will be
    Info there;
    const int32_t error = look(p, there);
    if (!error) return kEEXIST;
    if (error != kENOENT) return error;
    if (const int32_t refused = parent_for_new(p)) return refused;
    return result_of(nue_vfs_create_directory(p.host.c_str()), p, 0, kNoteWrite | kNoteLink);
}

int32_t remove_folder(const char* path) {
    checkpoint(self());
    Place p;
    Info there;
    if (const int32_t error = find_place(path, p)) return error;
    if (const int32_t error = look(p, there)) return error;
    if (there.kind != Kind::Directory) return kENOTDIR;
    if (p.is_mount || p.guest == "/" || p.guest == "/dev") return kEBUSY;
    if (!writable(p)) return kEROFS;
    if (!is_empty(p)) return kENOTEMPTY;
    return result_of(nue_vfs_remove(p.host.c_str()), p, kNoteDelete, kNoteWrite | kNoteLink);
}

int32_t remove_file(const char* path) {
    checkpoint(self());
    Place p;
    Info there;
    if (const int32_t error = find_place(path, p)) return error;
    if (const int32_t error = look(p, there)) return error;
    if (there.kind == Kind::Directory) return kEPERM;
    if (!writable(p)) return kEROFS;
    if (there.read_only) set_read_only(p, false);                        // whether a file may be written in is not asked on the console; Windows does
    return result_of(nue_vfs_remove(p.host.c_str()), p, kNoteDelete, kNoteWrite);
}

// Another way to write the same name: the machine would find the old one and leave it as it is, so it goes by a name that nobody has.
int32_t change_capitals(const Place& from, const Place& to) {
    Place between;
    Info there;
    for (int n = 0;; ++n) {
        between = place_of(from.guest + "." + std::to_string(n) + "~");
        if (look(between, there)) break;
    }
    if (const int32_t error = result_of(nue_vfs_rename(from.host.c_str(), between.host.c_str()))) return error;
    const int32_t error = result_of(nue_vfs_rename(between.host.c_str(), to.host.c_str()));
    if (error) nue_vfs_rename(between.host.c_str(), from.host.c_str());
    return error;
}

int32_t rename_path(const char* old_path, const char* new_path) {
    checkpoint(self());
    Place from, to;
    Info there, target;
    if (const int32_t error = find_place(old_path, from)) return error;
    if (const int32_t error = find_place(new_path, to)) return error;
    if (const int32_t error = look(from, there)) return error;
    if (from.is_mount || to.is_mount || from.guest == "/" || to.guest == "/") return kEBUSY;
    if (!writable(from)) return kEROFS;
    if (there.kind != Kind::Directory && to.must_be_directory) return kENOTDIR;
    to.must_be_directory = false;
    const int32_t missing = look(to, target);
    if (missing && missing != kENOENT) return missing;
    if (const int32_t refused = parent_for_new(to)) return refused;
    if (from.mount != to.mount) return kEXDEV;
    if (same_file(from.guest, to.guest)) {
        const int32_t error = from.guest == to.guest ? 0 : change_capitals(from, to);
        if (!error) changed(from.guest, kNoteRename);
        return error;
    }
    const bool into_itself = same_file(from.guest, to.guest.substr(0, from.guest.size())) && to.guest[from.guest.size()] == '/';
    if (there.kind == Kind::Directory && into_itself) return kEINVAL;
    if (!missing) {
        if (there.kind == Kind::Directory && target.kind != Kind::Directory) return kENOTDIR;
        if (there.kind != Kind::Directory && target.kind == Kind::Directory) return kEISDIR;
        if (target.kind == Kind::Directory) {
            if (!is_empty(to)) return kENOTEMPTY;
            if (const int32_t error = result_of(nue_vfs_remove(to.host.c_str()))) return error;
        } else if (target.read_only) {
            set_read_only(to, false);
        }
    }
    const nue_result done = nue_vfs_rename(from.host.c_str(), to.host.c_str());
    if (done < 0) {
        NUE_LOGW("ps4", "rename %s to %s: this machine refuses it (Windows does while one of them is open)", from.guest.c_str(), to.guest.c_str());
        return errno_of(done);
    }
    result_of(done, from, kNoteRename, kNoteWrite);
    return result_of(done, to, missing ? 0 : kNoteDelete, kNoteWrite);
}

// Titles are shut into their own folders: chdir is one of the calls the console refuses them. Relative paths begin at /app0.
int32_t enter_folder(const char* path) { return path ? kEPERM : kEFAULT; }

}  // namespace

int32_t sceKernelMkdir(const char* path, uint32_t) { return kernel(-make_folder(path)); }
int32_t sceKernelRmdir(const char* path) { return kernel(-remove_folder(path)); }
int32_t sceKernelUnlink(const char* path) { return kernel(-remove_file(path)); }
int32_t sceKernelRename(const char* from, const char* to) { return kernel(-rename_path(from, to)); }
int32_t mkdir(const char* path, uint32_t) { return posix(-make_folder(path)); }
int32_t rmdir(const char* path) { return posix(-remove_folder(path)); }
int32_t unlink(const char* path) { return posix(-remove_file(path)); }
int32_t rename(const char* from, const char* to) { return posix(-rename_path(from, to)); }
int32_t chdir(const char* path) { return posix(-enter_folder(path)); }

}  // namespace nue::legacy::ps4::system::files
