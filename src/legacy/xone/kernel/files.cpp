// Files and directories over NUE's virtual file system.
#include "kernel/api.hpp"
#include "kernel/completion.hpp"
#include "kernel/paths.hpp"

#include "nue/storage.h"

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <map>

namespace nue::legacy::xone::kernel {
namespace {

constexpr uint32_t kGenericRead = 0x80000000, kGenericWrite = 0x40000000, kGenericAll = 0x10000000, kReadData = 1, kWriteData = 2, kAppendData = 4, kDelete = 0x10000;
constexpr uint32_t kOverlapped = 0x40000000, kBackup = 0x02000000, kDeleteOnClose = 0x04000000;
constexpr uint32_t kAttributeReadOnly = 1, kAttributeDirectory = 0x10, kAttributeArchive = 0x20;
constexpr int32_t kIoDevice = 1117;

// Who has each file open, for the sharing rules (between the title's own handles: other programs are the system's business).
struct Share { uint32_t readers = 0, writers = 0, deleters = 0, share_read = 0, share_write = 0, share_delete = 0, handles = 0; };
std::mutex g_share_mutex;
std::map<std::string, Share>& shares() { static auto* m = new std::map<std::string, Share>; return *m; }
std::string share_key(const Path& p) { std::string s = p.full; for (char& c : s) if (c >= 'A' && c <= 'Z') c = char(c + 32); return s; }

class File final : public IoObject {
public:
    File() : IoObject(Kind::File) {}
    ~File() override {
        if (file) nue_file_close(file);
        if (!shared) return;
        std::lock_guard lock(g_share_mutex);
        const auto it = shares().find(key_name);
        Share& s = it->second;
        s.readers -= reads; s.writers -= writes; s.deleters -= deletes;
        s.share_read -= share & 1; s.share_write -= share >> 1 & 1; s.share_delete -= share >> 2 & 1;
        if (!--s.handles) shares().erase(it);
        if (delete_on_close) nue_vfs_remove(path.host.c_str());
    }
    nue_file file = 0;                                      // 0 for a directory
    Path path;
    std::string key_name;
    bool directory = false, overlapped = false, append = false, delete_on_close = false, shared = false;
    uint32_t reads = 0, writes = 0, deletes = 0, share = 0;
    std::mutex position_mutex;
    uint64_t position = 0;                                  // of handles without FILE_FLAG_OVERLAPPED
};

bool join_share(File& f) {
    std::lock_guard lock(g_share_mutex);
    Share& s = shares()[f.key_name];
    const bool fits = (!f.reads || s.share_read == s.handles) && (!f.writes || s.share_write == s.handles) && (!f.deletes || s.share_delete == s.handles)
                      && (f.share & 1 || !s.readers) && (f.share & 2 || !s.writers) && (f.share & 4 || !s.deleters);
    if (!fits) return false;
    ++s.handles;
    s.readers += f.reads; s.writers += f.writes; s.deleters += f.deletes;
    s.share_read += f.share & 1; s.share_write += f.share >> 1 & 1; s.share_delete += f.share >> 2 & 1;
    f.shared = true;
    return true;
}
bool may_delete(const Path& p) {
    std::lock_guard lock(g_share_mutex);
    const auto it = shares().find(share_key(p));
    return it == shares().end() || it->second.share_delete == it->second.handles;
}

bool stat_of(const Path& p, nue_stat& s) { s = {}; s.struct_size = sizeof s; return nue_vfs_stat(p.host.c_str(), &s) == NUE_OK && s.kind != NUE_ENTRY_NONE; }
bool is_directory(const Path& p) { nue_stat s; return stat_of(p, s) && s.kind == NUE_ENTRY_DIRECTORY; }
uint32_t not_found(const Path& p) { return p.root || is_directory(p.parent()) ? ERROR_FILE_NOT_FOUND_ : ERROR_PATH_NOT_FOUND_; }

FileTime file_time(int64_t unix_ms) { const uint64_t v = uint64_t(unix_ms * 10'000 + 116444736000000000ll); return {uint32_t(v), uint32_t(v >> 32)}; }
uint32_t attributes(nue_entry_kind kind, bool read_only) { return (kind == NUE_ENTRY_DIRECTORY ? kAttributeDirectory : kAttributeArchive) | (read_only ? kAttributeReadOnly : 0); }

Handle create(const Path& p, uint32_t access, uint32_t share, uint32_t disposition, uint32_t flags) {
    const auto refuse = [](uint32_t e) { set_last_error(e); return kInvalidHandle; };
    if (p.error) return refuse(p.error);
    if (disposition < 1 || disposition > 5) return refuse(ERROR_INVALID_PARAMETER_);
    const bool all = access & kGenericAll, read = all || access & (kGenericRead | kReadData), write = all || access & (kGenericWrite | kWriteData | kAppendData);
    if (disposition == 5 && !(access & (kGenericWrite | kGenericAll | kWriteData))) return refuse(ERROR_INVALID_PARAMETER_);
    nue_stat s;
    const bool exists = stat_of(p, s);
    auto f = std::make_unique<File>();
    f->path = p;
    f->key_name = share_key(p);
    f->share = share & 7;
    f->reads = read; f->writes = write; f->deletes = all || access & kDelete || flags & kDeleteOnClose;
    f->overlapped = flags & kOverlapped;
    f->delete_on_close = flags & kDeleteOnClose;
    f->append = !(access & (kGenericWrite | kGenericAll | kWriteData)) && access & kAppendData;
    if (exists && s.kind == NUE_ENTRY_DIRECTORY) {
        if (disposition == 1) return refuse(ERROR_FILE_EXISTS_);
        if (!(flags & kBackup) || disposition != 3) return refuse(ERROR_ACCESS_DENIED_);
        f->directory = true;
        const Handle h = open_handle(Ref<Object>::adopt(f.release()));
        set_last_error(0);
        return h ? h : refuse(ERROR_NOT_ENOUGH_MEMORY_);
    }
    if (!exists && (disposition == 3 || disposition == 5)) return refuse(not_found(p));
    if (!exists && !is_directory(p.parent())) return refuse(ERROR_PATH_NOT_FOUND_);
    if (exists && disposition == 1) return refuse(ERROR_FILE_EXISTS_);
    const bool changes = write || !exists || disposition == 2 || disposition == 5 || flags & kDeleteOnClose;
    if (changes && (!p.writable || (exists && s.read_only))) return refuse(ERROR_ACCESS_DENIED_);
    if (!join_share(*f)) return refuse(ERROR_SHARING_VIOLATION_);
    nue_open_flags o = 0;
    if (read || !write) o |= NUE_OPEN_READ;
    if (changes) o |= NUE_OPEN_WRITE;
    if (disposition != 3 && disposition != 5) o |= NUE_OPEN_CREATE;
    if (disposition == 2 || disposition == 5) o |= NUE_OPEN_TRUNCATE;
    if (flags & 0x08000000) o |= NUE_OPEN_SEQUENTIAL;
    if (flags & 0x10000000) o |= NUE_OPEN_RANDOM;
    const nue_result r = nue_file_open(p.host.c_str(), o, &f->file);
    if (r != NUE_OK) { f->delete_on_close = false; return refuse(error_from(r, ERROR_ACCESS_DENIED_)); }
    const Handle h = open_handle(Ref<Object>::adopt(f.release()));
    if (!h) return refuse(ERROR_NOT_ENOUGH_MEMORY_);
    set_last_error(exists && (disposition == 2 || disposition == 4) ? ERROR_ALREADY_EXISTS_ : 0);
    return h;
}

Ref<File> file_of(Handle h) {                               // a regular file
    Ref<File> f = find<File>(h, Kind::File);
    if (f && f->directory) { set_last_error(ERROR_INVALID_HANDLE_); return {}; }
    return f;
}

// One read or write at a position; `done` is what was transferred. The result is a Win32 error (ERROR_HANDLE_EOF when there was nothing to read).
uint32_t transfer(File& f, bool write, uint64_t at, void* buffer, uint32_t bytes, uint32_t& done) {
    size_t n = 0;
    done = 0;
    if (!bytes) return 0;
    const nue_result r = write ? nue_file_write_at(f.file, at, buffer, bytes, &n) : nue_file_read_at(f.file, at, buffer, bytes, &n);
    done = uint32_t(n);
    if (r >= 0) return !write && n == 0 ? ERROR_HANDLE_EOF_ : 0;
    return error_from(r, kIoDevice);
}

Bool read_write(Handle handle, bool write, void* buffer, uint32_t bytes, uint32_t* done, Overlapped* o) {
    if (done) *done = 0;
    Ref<File> f = file_of(handle);
    if (!f) return 0;
    if (write ? !f->writes : !f->reads) return fail(ERROR_ACCESS_DENIED_);
    if (f->overlapped && !o) return fail(ERROR_INVALID_PARAMETER_);
    checkpoint(self());
    if (!f->overlapped) {
        std::lock_guard lock(f->position_mutex);
        uint64_t at = o ? o->pointer : f->position;
        if (write && (f->append || (o && o->pointer == ~0ull))) nue_file_size(f->file, &at);
        uint32_t n = 0;
        if (o) begin_io(*f, *o);
        const uint32_t error = transfer(*f, write, at, buffer, bytes, n);
        f->position = at + n;
        if (done) *done = n;
        if (o) {
            if (error == 0) { end_io(*f, *o, 0, n); return 1; }
            o->internal = status_of(error);
            return fail(error);
        }
        return error == 0 || error == ERROR_HANDLE_EOF_ ? 1 : fail(error);
    }
    uint64_t at = o->pointer;
    if (write && (f->append || at == ~0ull)) nue_file_size(f->file, &at);
    begin_io(*f, *o);
    run_async([f, write, at, buffer, bytes, o] {
        uint32_t n = 0;
        const uint32_t error = transfer(*f, write, at, buffer, bytes, n);
        end_io(*f, *o, error, n);
    });
    return fail(ERROR_IO_PENDING_);
}

}  // namespace

Handle CreateFileW(const char16_t* path, uint32_t access, uint32_t share, void*, uint32_t disposition, uint32_t flags, Handle) { return create(resolve_path(path), access, share, disposition, flags); }
Handle CreateFileA(const char* path, uint32_t access, uint32_t share, void*, uint32_t disposition, uint32_t flags, Handle) { return create(resolve_path(std::string(path ? path : "")), access, share, disposition, flags); }
Handle CreateFile2(const char16_t* path, uint32_t access, uint32_t share, uint32_t disposition, const void* extended) {
    struct Extended { uint32_t size, attributes, flags, qos; void* security; Handle like; };
    const auto* x = static_cast<const Extended*>(extended);
    return create(resolve_path(path), access, share, disposition, x ? x->flags | (x->attributes & 0xFFFF) : 0);
}

Bool ReadFile(Handle file, void* buffer, uint32_t bytes, uint32_t* read, Overlapped* o) { return read_write(file, false, buffer, bytes, read, o); }
Bool WriteFile(Handle file, const void* buffer, uint32_t bytes, uint32_t* written, Overlapped* o) { return read_write(file, true, const_cast<void*>(buffer), bytes, written, o); }
Bool FlushFileBuffers(Handle h) {
    const auto f = file_of(h);
    if (!f) return 0;
    if (!f->writes) return fail(ERROR_ACCESS_DENIED_);
    const nue_result r = nue_file_sync(f->file);
    return r >= 0 ? 1 : fail(error_from(r, kIoDevice));
}
Bool SetEndOfFile(Handle h) {
    const auto f = file_of(h);
    if (!f) return 0;
    if (!f->writes) return fail(ERROR_ACCESS_DENIED_);
    std::lock_guard lock(f->position_mutex);
    const nue_result r = nue_file_set_size(f->file, f->position);
    return r >= 0 ? 1 : fail(error_from(r, ERROR_DISK_FULL_));
}
Bool GetFileSizeEx(Handle h, int64_t* size) {
    const auto f = file_of(h);
    if (!f) return 0;
    uint64_t n = 0;
    const nue_result r = nue_file_size(f->file, &n);
    if (r < 0) return fail(error_from(r, kIoDevice));
    *size = int64_t(n);
    return 1;
}
Bool SetFilePointerEx(Handle h, int64_t distance, int64_t* position, uint32_t method) {
    const auto f = file_of(h);
    if (!f) return 0;
    if (method > 2) return fail(ERROR_INVALID_PARAMETER_);
    std::lock_guard lock(f->position_mutex);
    uint64_t from = method == 1 ? f->position : 0;
    if (method == 2) nue_file_size(f->file, &from);
    const int64_t to = int64_t(from) + distance;
    if (to < 0) return fail(ERROR_NEGATIVE_SEEK_);
    f->position = uint64_t(to);
    if (position) *position = to;
    return 1;
}
uint32_t SetFilePointer(Handle h, int32_t distance, int32_t* high, uint32_t method) {
    int64_t position = 0;
    const int64_t d = high ? int64_t(uint64_t(uint32_t(*high)) << 32 | uint32_t(distance)) : distance;
    if (!high) {                                            // the result must fit in 32 bits
        int64_t now = 0;
        if (!SetFilePointerEx(h, 0, &now, 1)) return ~0u;
        if (!SetFilePointerEx(h, d, &position, method)) return ~0u;
        if (position >> 32) { SetFilePointerEx(h, now, nullptr, 0); set_last_error(ERROR_INVALID_PARAMETER_); return ~0u; }
    } else {
        if (!SetFilePointerEx(h, d, &position, method)) return ~0u;
        *high = int32_t(position >> 32);
    }
    if (uint32_t(position) == ~0u) set_last_error(0);
    return uint32_t(position);
}

Bool GetFileInformationByHandleEx(Handle h, int32_t what, void* out, uint32_t bytes) {
    const auto f = find<File>(h, Kind::File);
    if (!f) return 0;
    struct Basic { FileTime created, accessed, written, changed; uint32_t attributes, pad; };
    struct Standard { int64_t allocated, end; uint32_t links; uint8_t deleting, directory; };
    nue_stat s;
    if (what != 0 && what != 1) return fail(ERROR_INVALID_PARAMETER_);
    if (bytes < (what ? sizeof(Standard) : sizeof(Basic))) return fail(ERROR_BAD_LENGTH_);
    if (!stat_of(f->path, s)) return fail(ERROR_FILE_NOT_FOUND_);
    if (what == 0) {
        const FileTime written = file_time(s.modified_unix_ms);
        *static_cast<Basic*>(out) = {file_time(s.created_unix_ms), written, written, written, attributes(s.kind, s.read_only), 0};
    } else {
        uint64_t size = 0;
        if (f->file) nue_file_size(f->file, &size);         // the directory entry may be behind an open file
        *static_cast<Standard*>(out) = {int64_t(round_up(size, 4096)), int64_t(size), 1, uint8_t(f->delete_on_close), uint8_t(f->directory)};
    }
    return 1;
}

namespace {
struct AttributeData { uint32_t attributes; FileTime created, accessed, written; uint32_t size_high, size_low; };
static_assert(sizeof(AttributeData) == 36);
Bool attributes_of(const Path& p, int32_t level, void* out) {
    if (level != 0) return fail(ERROR_INVALID_PARAMETER_);
    if (p.error) return fail(p.error);
    nue_stat s;
    if (!stat_of(p, s)) return fail(not_found(p));
    const FileTime written = file_time(s.modified_unix_ms);
    const uint64_t size = s.kind == NUE_ENTRY_DIRECTORY ? 0 : s.size;
    *static_cast<AttributeData*>(out) = {attributes(s.kind, s.read_only), file_time(s.created_unix_ms), written, written, uint32_t(size >> 32), uint32_t(size)};
    return 1;
}
Bool remove_file(const Path& p) {
    if (p.error) return fail(p.error);
    nue_stat s;
    if (!stat_of(p, s)) return fail(not_found(p));
    if (s.kind == NUE_ENTRY_DIRECTORY || !p.writable || s.read_only) return fail(ERROR_ACCESS_DENIED_);
    if (!may_delete(p)) return fail(ERROR_SHARING_VIOLATION_);
    const nue_result r = nue_vfs_remove(p.host.c_str());
    return r >= 0 ? 1 : fail(error_from(r, ERROR_ACCESS_DENIED_));
}
Bool create_directory(const Path& p) {
    if (p.error) return fail(p.error);
    nue_stat s;
    if (stat_of(p, s)) return fail(p.root ? ERROR_ACCESS_DENIED_ : ERROR_ALREADY_EXISTS_);
    if (!is_directory(p.parent())) return fail(ERROR_PATH_NOT_FOUND_);
    if (!p.writable) return fail(ERROR_ACCESS_DENIED_);
    const nue_result r = nue_vfs_create_directory(p.host.c_str());
    return r >= 0 ? 1 : fail(error_from(r, ERROR_ACCESS_DENIED_));
}
Bool remove_directory(const Path& p) {
    if (p.error) return fail(p.error);
    nue_stat s;
    if (!stat_of(p, s)) return fail(not_found(p));
    if (s.kind != NUE_ENTRY_DIRECTORY) return fail(ERROR_DIRECTORY_);
    if (!p.writable || p.root) return fail(ERROR_ACCESS_DENIED_);
    bool any = false;
    nue_vfs_list(p.host.c_str(), [](void* u, const nue_dir_entry*) -> nue_bool { *static_cast<bool*>(u) = true; return NUE_FALSE; }, &any);
    if (any) return fail(ERROR_DIR_NOT_EMPTY_);
    const nue_result r = nue_vfs_remove(p.host.c_str());
    return r >= 0 ? 1 : fail(error_from(r, ERROR_ACCESS_DENIED_));
}
uint32_t copy_file(const Path& from, const Path& to, bool only_new) {
    if (from.error) return from.error;
    if (to.error) return to.error;
    nue_stat s;
    if (!stat_of(from, s)) return not_found(from);
    if (s.kind == NUE_ENTRY_DIRECTORY) return ERROR_ACCESS_DENIED_;
    nue_stat t;
    const bool exists = stat_of(to, t);
    if (exists && only_new) return ERROR_FILE_EXISTS_;
    if (exists && (t.kind == NUE_ENTRY_DIRECTORY || t.read_only)) return ERROR_ACCESS_DENIED_;
    if (!to.writable) return ERROR_ACCESS_DENIED_;
    if (!exists && !is_directory(to.parent())) return ERROR_PATH_NOT_FOUND_;
    nue_file in = 0, out = 0;
    nue_result r = nue_file_open(from.host.c_str(), NUE_OPEN_READ | NUE_OPEN_SEQUENTIAL, &in);
    if (r == NUE_OK) r = nue_file_open(to.host.c_str(), NUE_OPEN_WRITE | NUE_OPEN_CREATE | NUE_OPEN_TRUNCATE, &out);
    std::vector<uint8_t> block(1 << 20);
    while (r >= 0) {
        size_t n = 0, written = 0;
        r = nue_file_read(in, block.data(), block.size(), &n);
        if (r == NUE_ERR_END_OF_DATA || (r >= 0 && !n)) { r = NUE_OK; break; }
        if (r >= 0) r = nue_file_write(out, block.data(), n, &written);
        if (r >= 0 && written != n) r = NUE_ERR_IO;
    }
    if (in) nue_file_close(in);
    if (out) nue_file_close(out);
    return r >= 0 ? 0 : error_from(r, kIoDevice);
}
}  // namespace

Bool GetFileAttributesExW(const char16_t* path, int32_t level, void* out) { return attributes_of(resolve_path(path), level, out); }
Bool GetFileAttributesExA(const char* path, int32_t level, void* out) { return attributes_of(resolve_path(std::string(path)), level, out); }
Bool DeleteFileW(const char16_t* path) { return remove_file(resolve_path(path)); }
Bool DeleteFileA(const char* path) { return remove_file(resolve_path(std::string(path))); }
Bool CreateDirectoryW(const char16_t* path, void*) { return create_directory(resolve_path(path)); }
Bool CreateDirectoryA(const char* path, void*) { return create_directory(resolve_path(std::string(path))); }
Bool RemoveDirectoryW(const char16_t* path) { return remove_directory(resolve_path(path)); }
Bool RemoveDirectoryA(const char* path) { return remove_directory(resolve_path(std::string(path))); }

Bool MoveFileExW(const char16_t* from_path, const char16_t* to_path, uint32_t flags) {
    const Path from = resolve_path(from_path), to = resolve_path(to_path);
    if (from.error || to.error) return fail(from.error ? from.error : to.error);
    nue_stat s, t;
    if (!stat_of(from, s)) return fail(not_found(from));
    if (!is_directory(to.parent())) return fail(ERROR_PATH_NOT_FOUND_);
    if (!from.writable || !to.writable) return fail(ERROR_ACCESS_DENIED_);
    if (!may_delete(from)) return fail(ERROR_SHARING_VIOLATION_);
    const bool same = share_key(from) == share_key(to);
    if (!same && stat_of(to, t)) {
        if (!(flags & 1)) return fail(ERROR_ALREADY_EXISTS_);
        if (t.kind == NUE_ENTRY_DIRECTORY || t.read_only || s.kind == NUE_ENTRY_DIRECTORY || !may_delete(to)) return fail(ERROR_ACCESS_DENIED_);
    }
    if (from.full[0] == to.full[0]) {
        const nue_result r = nue_vfs_rename(from.host.c_str(), to.host.c_str());
        return r >= 0 ? 1 : fail(error_from(r, ERROR_ACCESS_DENIED_));
    }
    if (!(flags & 2) || s.kind == NUE_ENTRY_DIRECTORY) return fail(17 /* ERROR_NOT_SAME_DEVICE */);
    if (const uint32_t e = copy_file(from, to, false)) return fail(e);
    return remove_file(from);
}
// The progress routine of the parameters is not called: the copy is made in one go. A cancel flag already set is honoured.
int32_t CopyFile2(X64Context&, const char16_t* from, const char16_t* to, const void* parameters) {
    struct Parameters { uint32_t size, flags; const Bool* cancel; uint64_t routine, context; };
    const auto* p = static_cast<const Parameters*>(parameters);
    const auto result = [](uint32_t e) { return e ? int32_t(0x80070000 | e) : 0; };
    if (p && p->cancel && *p->cancel) return result(1235 /* ERROR_REQUEST_ABORTED */);
    return result(copy_file(resolve_path(from), resolve_path(to), p && p->flags & 1));
}

Bool GetDiskFreeSpaceExW(const char16_t* path, uint64_t* available, uint64_t* total, uint64_t* free) {
    const Path p = resolve_path(path ? path : u"\\");
    if (p.error) return fail(p.error);
    char native[1024];
    size_t n = 0;
    if (nue_vfs_resolve(p.host.c_str(), p.writable ? NUE_TRUE : NUE_FALSE, native, sizeof native, &n) < 0) return fail(ERROR_PATH_NOT_FOUND_);
    std::error_code error;
    const auto space = std::filesystem::space(std::filesystem::path(reinterpret_cast<const char8_t*>(native)), error);
    if (error) return fail(ERROR_PATH_NOT_FOUND_);
    if (available) *available = space.available;
    if (total) *total = space.capacity;
    if (free) *free = space.free;
    return 1;
}

// ---------------------------------------------------------------------------------------------------- directory listings
namespace {

struct Found { std::u16string name; nue_entry_kind kind; uint64_t size; int64_t modified; bool read_only; };
class Find final : public Object {
public:
    Find() : Object(Kind::Find) {}
    std::vector<Found> list;
    size_t next = 0;
};
char16_t upper(char16_t c) {
    if (c < 0x80) return c >= 'a' && c <= 'z' ? char16_t(c - 32) : c;
    if ((c >= 0xE0 && c <= 0xFE && c != 0xF7) || (c >= 0x3B1 && c <= 0x3C9 && c != 0x3C2) || (c >= 0x430 && c <= 0x44F)) return char16_t(c - 32);
    return c;
}
// Windows' wildcards as the documentation of FsRtlIsNameInExpression gives them, after the changes FindFirstFile makes in the pattern: "*.*" is "*"; "?" is one
// character, or none before a dot and at the end; a dot before a wildcard or at the end of the pattern is a dot or the end of the name; a star before a dot does
// not go past the last dot of the name. In "." and ".." (`dots`) a "?" also takes a dot.
bool matches_from(const char16_t* p, const char16_t* n, bool dots) {
    for (; *p; ++p) {
        if (*p == '*') {
            const char16_t* last = nullptr;
            if (p[1] == '.') for (const char16_t* q = n; *q; ++q) if (*q == '.') last = q;
            for (;; ++n) { if (matches_from(p + 1, n, dots)) return true; if (!*n || n == last) return false; }
        }
        if (*p == '?') {
            if (*n && (*n != '.' || (dots && !matches_from(p + 1, n, true)))) ++n;
            continue;
        }
        if (*p == '.' && (!p[1] || p[1] == '*' || p[1] == '?')) { if (*n == '.') ++n; else if (*n) return false; continue; }
        if (!*n || upper(*p) != upper(*n)) return false;
        ++n;
    }
    return !*n;
}
bool matches(const char16_t* p, const char16_t* n) { return (p[0] == '*' && p[1] == '.' && p[2] == '*' && !p[3]) || matches_from(p, n, n[0] == '.' && (!n[1] || (n[1] == '.' && !n[2]))); }

template <class C> struct Data { uint32_t attributes; FileTime created, accessed, written; uint32_t size_high, size_low, reserved0, reserved1; C name[260], short_name[14]; };
static_assert(sizeof(Data<char16_t>) == 592 && sizeof(Data<char>) == 320);
template <class C> void fill(void* out, const Found& f) {
    auto& d = *static_cast<Data<C>*>(out);
    std::memset(&d, 0, sizeof d);
    d.attributes = attributes(f.kind, f.read_only);
    d.created = d.accessed = d.written = file_time(f.modified);        // the list only has the time of the last write
    d.size_high = uint32_t(f.size >> 32);
    d.size_low = uint32_t(f.size);
    if constexpr (sizeof(C) == 2) std::copy_n(f.name.data(), std::min<size_t>(f.name.size(), 259), d.name);
    else { const std::string s = utf8(f.name.data(), f.name.size()); std::copy_n(s.data(), std::min<size_t>(s.size(), 259), d.name); }
}
template <class C> Handle find_first(std::string guest, void* out) {
    const auto refuse = [](uint32_t e) { set_last_error(e); return kInvalidHandle; };
    for (char& ch : guest) if (ch == '/') ch = '\\';
    const size_t cut = guest.find_last_of("\\:");
    const std::string pattern = cut == std::string::npos ? guest : guest.substr(cut + 1);
    const Path directory = resolve_path(cut == std::string::npos ? "." : guest.substr(0, cut + 1));
    if (directory.error) return refuse(directory.error);
    if (pattern.empty()) return refuse(ERROR_FILE_NOT_FOUND_);
    if (!is_directory(directory)) return refuse(ERROR_PATH_NOT_FOUND_);
    if (pattern == "." && !directory.root) return find_first<C>(directory.full, out);         // the folder itself
    auto find = Ref<Find>::adopt(new Find);
    const std::u16string wide = utf16(pattern);
    struct Context { Find* find; const char16_t* pattern; } context{find.get(), wide.c_str()};
    const auto add = [](void* u, const nue_dir_entry* e) -> nue_bool {
        auto& x = *static_cast<Context*>(u);
        Found f{utf16(e->name, std::strlen(e->name)), e->kind, e->kind == NUE_ENTRY_DIRECTORY ? 0 : e->size, e->modified_unix_ms, false};
        if (matches(x.pattern, f.name.c_str())) x.find->list.push_back(std::move(f));
        return NUE_TRUE;
    };
    nue_vfs_list(directory.host.c_str(), add, &context);
    std::sort(find->list.begin(), find->list.end(), [](const Found& a, const Found& b) {       // the order of the console's file system
        return std::lexicographical_compare(a.name.begin(), a.name.end(), b.name.begin(), b.name.end(), [](char16_t x, char16_t y) { return upper(x) < upper(y); });
    });
    if (!directory.root) {
        nue_stat s;
        stat_of(directory, s);
        std::vector<Found> dots;
        for (const char16_t* name : {u".", u".."}) if (matches(wide.c_str(), name)) dots.push_back({name, NUE_ENTRY_DIRECTORY, 0, s.modified_unix_ms, false});
        find->list.insert(find->list.begin(), dots.begin(), dots.end());
    }
    if (find->list.empty()) return refuse(ERROR_FILE_NOT_FOUND_);
    fill<C>(out, find->list[find->next++]);
    const Handle h = open_handle(find);
    return h ? h : refuse(ERROR_NOT_ENOUGH_MEMORY_);
}
template <class C> Bool find_next(Handle h, void* out) {
    const auto find = kernel::find<Find>(h, Kind::Find);
    if (!find) return 0;
    if (find->next >= find->list.size()) return fail(ERROR_NO_MORE_FILES_);
    fill<C>(out, find->list[find->next++]);
    return 1;
}

}  // namespace

Handle FindFirstFileExW(const char16_t* path, int32_t level, void* out, int32_t search, void*, uint32_t) {
    if (level > 1 || search > 1) { set_last_error(ERROR_INVALID_PARAMETER_); return kInvalidHandle; }
    return find_first<char16_t>(utf8(path), out);
}
Handle FindFirstFileExA(const char* path, int32_t level, void* out, int32_t search, void*, uint32_t) {
    if (level > 1 || search > 1) { set_last_error(ERROR_INVALID_PARAMETER_); return kInvalidHandle; }
    return find_first<char>(path, out);
}
Bool FindNextFileW(Handle find, void* out) { return find_next<char16_t>(find, out); }
Bool FindNextFileA(Handle find, void* out) { return find_next<char>(find, out); }
Bool FindClose(Handle handle) { return find<Find>(handle, Kind::Find) && close_handle(handle) ? 1 : fail(ERROR_INVALID_HANDLE_); }

}  // namespace nue::legacy::xone::kernel
