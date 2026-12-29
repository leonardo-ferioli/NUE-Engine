// What a title changes on an open file: dates and attributes, the name, whether it is deleted, where it is read, how long it is, and whom it tells of its overlapped work.
#include "io/files.hpp"
#include "io/marks.hpp"
#include "io/requests.hpp"

#include "nue/core.h"

#include <cstring>
#include <utility>

namespace nue::legacy::xbox::system::io {
namespace {
struct Rule { uint8_t shortest, access; };                          // access: a bit of FileObject::Access; the console keeps no others
constexpr Rule rule(uint32_t what) {
    switch (what) {
        case kFileBasic: return {sizeof(BasicInformation), 0};
        case kFileRename: return {sizeof(RenameInformation), kDeleteBit};
        case kFileLink: return {sizeof(RenameInformation), 0};
        case kFileDisposition: return {1, kDeleteBit};
        case kFilePosition: return {8, 0};
        case kFileMode: return {4, 0};
        case kFileAllocation: case kFileEndOfFile: return {8, kWriteBit};
        case kFileCompletion: return {sizeof(CompletionInformation), 0};
        default: return {};
    }
}
bool on_fatx(const Node& n) { return n.volume->kind == Volume::Kind::Fatx; }

NtStatus set_basic(Node& n, const BasicInformation& b) {
    if (!on_fatx(n) || n.path == "\\") return kStatusInvalidDeviceRequest;
    if (b.FileAttributes & kDirectory && !n.directory) return kStatusInvalidParameter;
    if (b.FileAttributes) n.attributes = b.FileAttributes & kKeptAttributes;               // kNormal: none. 0: as they are
    for (const auto& [from, to] : {std::pair{b.CreationTime, &n.creation}, std::pair{b.LastAccessTime, &n.access}, std::pair{b.LastWriteTime, &n.write}}) if (from > 0) *to = rounded_date(from);
    n.dated = true;
    return kStatusSuccess;
}

NtStatus set_disposition(Node& n, FileObject& f, bool gone) {
    if (gone) {
        if (!on_fatx(n) || n.path.size() <= 1 || n.attributes & kReadOnly) return kStatusCannotDelete;
        if (n.directory && !empty_directory(n)) return kStatusDirectoryNotEmpty;
    }
    n.delete_pending = gone;
    f.Access = uint8_t(gone ? f.Access | kDeletePendingBit : f.Access & ~kDeletePendingBit);
    return kStatusSuccess;
}

// Another name on the same volume. What is open keeps its handles. `buffer`: a RenameInformation of the title.
NtStatus rename(Kernel& k, Request& r, uint32_t buffer) {
    Node& n = *r.node;
    if (!on_fatx(n) || n.path.size() <= 1) return kStatusInvalidParameter;
    const RenameInformation to = *k.ptr<RenameInformation>(buffer);
    const uint32_t name = buffer + uint32_t(offsetof(RenameInformation, FileName));
    const std::string_view text = k.text(name);
    std::string path;
    Volume* v = nullptr;
    // A name alone stays in the directory it is in.
    NtStatus status = kStatusSuccess;
    if (!to.RootDirectory && !text.empty() && text.find('\\') == std::string_view::npos) {
        v = n.volume;
        path = std::string(parent_of(n.path));
        if (path.back() != '\\') path += '\\';
        path += text;
    } else status = find_place(k, {to.RootDirectory, name, 0}, v, path);
    if (status != kStatusSuccess) return status;
    if (v != n.volume) return kStatusNotSameDevice;
    if ((status = check_path(*v, path)) != kStatusSuccess) return status;
    if (path.size() > 1 && path.back() == '\\') path.pop_back();
    if (path.size() <= 1) return kStatusInvalidParameter;

    const std::string from = Objects::key(n.path), target = Objects::key(path);
    if (n.directory && target.starts_with(from + '\\')) return kStatusInvalidParameter;     // into itself
    if (target != from) {
        std::shared_ptr<Node> there;
        status = node_at(k, *v, path, there);
        if (status != kStatusSuccess && status != kStatusObjectNameNotFound) return status;
        if (status == kStatusSuccess) {
            if (!to.ReplaceIfExists || there->directory || there->attributes & kReadOnly) return kStatusObjectNameCollision;
            if (there->opens) return kStatusAccessDenied;
            if ((status = remove(k, *there)) != kStatusSuccess) return status;
        }
    }
    if (n.directory) {                                              // Windows does not move a directory with an open file in it, and neither does the console
        for (const auto& [key, open] : v->nodes) {
            const std::shared_ptr<Node> inside = open.lock();
            if (inside && inside->opens && key.starts_with(from + '\\')) return kStatusAccessDenied;
        }
    }
    settle(k, n);
    if (n.file) nue_file_close(n.file);                             // opened again when somebody reads or writes
    n.file = 0;
    const std::string old = host_path(*v, n.path), now_at = host_path(*v, path);
    nue_result result = NUE_OK;
    if (target == from) {                                           // only the case: the host would find the old name under the new one, so it goes by a third that no title can have
        const std::string between = old + "%01";
        result = nue_vfs_rename(old.c_str(), between.c_str());
        if (NUE_SUCCEEDED(result)) result = nue_vfs_rename(between.c_str(), now_at.c_str());
    } else result = nue_vfs_rename(old.c_str(), now_at.c_str());
    if (NUE_FAILED(result)) {
        k.bridge.log("xbox: the host does not rename " + old + " to " + now_at + ": " + nue_result_name(result));
        return status_of(result);
    }
    move_marks(*v, n.path, path);
    v->nodes.erase(from);
    n.path = path;
    remember(*v, r.node);
    return kStatusSuccess;
}

NtStatus set_completion(Kernel& k, FileObject& f, const CompletionInformation& c) {
    if (f.CompletionContext || f.Flags & kSynchronousFile) return kStatusInvalidParameter;  // once, and only for overlapped work
    uint32_t port = 0;
    if (const NtStatus status = k.objects.find(c.Port, ObjectType::IoCompletion, port); status != kStatusSuccess) return status;
    const uint32_t context = k.allocate(sizeof(CompletionContext));
    if (!context) return kStatusInsufficientResources;
    *k.ptr<CompletionContext>(context) = {port, c.Key};
    k.objects.reference(port);
    f.CompletionContext = context;
    return kStatusSuccess;
}

NtStatus set(Kernel& k, Request& r, uint32_t what, uint32_t buffer) {
    const uint8_t* const from = k.ptr<uint8_t>(buffer);
    FileObject& f = *k.ptr<FileObject>(r.file);
    Node& n = *r.node;
    const auto wide = [&] { int64_t v; std::memcpy(&v, from, sizeof(v)); return v; };
    if (what == kFilePosition) {
        const int64_t place = wide();
        if (place < 0 || (f.Flags & kUnbuffered && place % n.volume->sector)) return kStatusInvalidParameter;
        f.CurrentByteOffset = place;
        return kStatusSuccess;
    }
    if (what == kFileCompletion) { CompletionInformation c; std::memcpy(&c, from, sizeof(c)); return set_completion(k, f, c); }
    if (n.path.empty()) return kStatusInvalidParameter;
    switch (what) {
        case kFileBasic: { BasicInformation b; std::memcpy(&b, from, sizeof(b)); return set_basic(n, b); }
        case kFileDisposition: return set_disposition(n, f, *from != 0);
        case kFileRename: return rename(k, r, buffer);
        case kFileMode: {
            uint32_t mode; std::memcpy(&mode, from, sizeof(mode));
            if (mode & ~(kWriteThrough | kSequentialOnly | kSynchronousAlert | kSynchronousNonalert)) return kStatusInvalidParameter;
            f.Flags = uint8_t(mode & kSequentialOnly ? f.Flags | kSequentialFile : f.Flags & ~kSequentialFile);
            r.open->options = (r.open->options & ~kSequentialOnly) | (mode & kSequentialOnly);
            return kStatusSuccess;
        }
        case kFileEndOfFile: case kFileAllocation: {
            const int64_t bytes = wide();
            if (n.directory || !on_fatx(n)) return kStatusInvalidDeviceRequest;
            if (bytes < 0) return kStatusInvalidParameter;
            if (uint64_t(bytes) >> 32) return kStatusDiskFull;
            // An allocation ends at a cluster: it only matters when it is less than there is, and then the file ends with it.
            if (what == kFileAllocation && uint64_t(bytes) >= n.size) return clusters(uint64_t(bytes)) - clusters(n.size) <= free_clusters(k, *n.volume) ? kStatusSuccess : kStatusDiskFull;
            const NtStatus status = set_size(k, n, uint64_t(bytes));
            if (status == kStatusSuccess) n.write = now(k);
            return status;
        }
        default: return kStatusInvalidParameter;                    // links to a file: FATX has none
    }
}

NtStatus NtSetInformationFile(X86Context& ctx, uint32_t handle, Guest<IoStatusBlock> status_block, uint32_t buffer, uint32_t bytes, uint32_t what) {
    Kernel& k = Kernel::of(ctx);
    const Rule must = rule(what);
    if (!must.shortest) return kStatusInvalidInfoClass;
    if (bytes < must.shortest) return kStatusInfoLengthMismatch;
    std::shared_ptr<Request> r;
    if (const NtStatus status = begin(k, handle, 0, 0, 0, status_block.address, must.access, r); status != kStatusSuccess) return status;
    const NtStatus status = set(k, *r, what, buffer);
    return answer(*r, status, 0);
}
}  // namespace

void add_set_information(Exports& e) { NUE_XBOX_EXPORT(e, NtSetInformationFile); }

}  // namespace nue::legacy::xbox::system::io
