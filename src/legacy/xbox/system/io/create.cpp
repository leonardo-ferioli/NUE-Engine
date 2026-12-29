// Opening and creating files, in the order in which the console's file systems look at things: a title asks for a status by name often enough (`C0000034`: there is no save yet).
#include "io/devices.hpp"
#include "io/files.hpp"
#include "io/marks.hpp"
#include "io/requests.hpp"

#include "ke/ke.hpp"

namespace nue::legacy::xbox::system::io {
namespace {
constexpr uint32_t kChanges = kWriteData | kAppendData | kWriteEa | kWriteAttributes | kDelete | kDeleteChild;

uint32_t without_generic(uint32_t access) {
    if (access & kGenericRead) access |= kReadControl | kReadData | kReadAttributes | kReadEa | kSynchronize;
    if (access & kGenericWrite) access |= kReadControl | kWriteData | kWriteAttributes | kWriteEa | kAppendData | kSynchronize;
    if (access & kGenericExecute) access |= kReadControl | kSynchronize | kReadAttributes | kExecute;
    if (access & kGenericAll) access |= kAllFileAccess;
    return access & 0x0FFFFFFF;
}
bool opens_only(const Wish& w) { return w.disposition == kOpen || w.disposition == kOpenIf; }

// What IoCreateFile looks at when it is told to. NtCreateFile does not tell it to.
bool good_parameters(const Wish& w) {
    const uint32_t both = kSynchronousAlert | kSynchronousNonalert;
    if (w.attributes & ~kAllAttributes || w.share & ~kShareAll || w.disposition > kOverwriteIf || w.options & ~kAllOptions) return false;
    if ((w.options & both && !(w.access & kSynchronize)) || (w.options & both) == both || (w.options & kDeleteOnClose && !(w.access & kDelete))) return false;
    if (w.options & kDirectoryFile && !(w.options & kNonDirectoryFile)) {
        const uint32_t fit = kDirectoryFile | both | kWriteThrough | kOpenForBackup | kDeleteOnClose | kFreeSpaceQuery | kOpenByFileId;
        if (w.options & ~fit || (w.disposition != kCreate && !opens_only(w))) return false;
    }
    return !(w.options & kNoBuffering && w.access & kAppendData);
}

struct Opening { Kernel& k; Volume& v; const Wish& w; uint32_t access; };

// The file object. The node is as the title asked for it by now.
NtStatus make_file(const Opening& o, const std::shared_ptr<Node>& node, uint32_t& file) {
    auto open = std::make_shared<OpenFile>();
    open->node = node;
    open->access = o.access;
    open->options = o.w.options;
    open->dismounts = o.v.dismounts;
    open->delete_on_close = o.w.options & kDeleteOnClose;
    file = o.k.objects.create(ObjectType::File, sizeof(FileObject), std::move(open));
    if (!file) return kStatusInsufficientResources;
    FileObject& f = *o.k.ptr<FileObject>(file);
    f.Type = kIoFile;
    f.DeviceObject = o.v.device;
    f.LockCount = -1;
    ke::fill_header(o.k, file + uint32_t(offsetof(FileObject, Lock)), kSynchronizationEvent, sizeof(KEvent), 0);
    ke::fill_header(o.k, file + uint32_t(offsetof(FileObject, Event)), kNotificationEvent, sizeof(KEvent), 1);
    if (o.w.options & (kSynchronousAlert | kSynchronousNonalert)) f.Flags |= kSynchronousFile;
    if (o.w.options & kSynchronousAlert) f.Flags |= kAlertableFile;
    if (o.w.options & kNoBuffering || node->path.empty()) f.Flags |= kUnbuffered;           // a volume always is
    if (o.w.options & kSequentialOnly) f.Flags |= kSequentialFile;
    if (o.access & kAppendData && !(o.access & kWriteData)) f.Flags |= kAppendOnly;
    if (o.v.kind == Volume::Kind::Disc) f.Access = access_bits(o.access, o.w.share);        // nobody is in anybody's way there
    else check_share(f, o.access, o.w.share, node->share, true);
    ++node->opens;
    remember(o.v, node);
    device_opened(o.k, o.v.device);
    return kStatusSuccess;
}
NtStatus may_share(const Opening& o, Node& node) {
    if (o.v.kind == Volume::Kind::Disc) return kStatusSuccess;
    FileObject probe{};
    return check_share(probe, o.access, o.w.share, node.share, false);
}

NtStatus open_volume(const Opening& o, const std::shared_ptr<Node>& node, uint32_t& file, uint32_t& information) {
    if (!opens_only(o.w)) return kStatusAccessDenied;
    if (o.w.options & kDirectoryFile) return kStatusNotADirectory;
    if (o.w.options & kDeleteOnClose) return kStatusCannotDelete;
    if (o.w.flags & kOpenTargetDirectory) return kStatusInvalidParameter;
    if (const NtStatus status = may_share(o, *node); status != kStatusSuccess) return status;
    information = kOpened;
    return make_file(o, node, file);
}

void set_fresh(const Opening& o, Node& node) {                      // what a new file and an overwritten one have in common
    node.attributes = o.w.attributes & kKeptAttributes;
    node.dated = node.attributes != 0;
    node.write = node.access = now(o.k);
}
// Room for as much as the title says it is going to write. On the console the clusters are taken; here only asked for.
NtStatus room_for(const Opening& o, const Node& node) {
    const uint64_t wanted = clusters(uint64_t(o.w.allocation)), has = clusters(node.size);
    return wanted <= has || wanted - has <= free_clusters(o.k, o.v) ? kStatusSuccess : kStatusDiskFull;
}

NtStatus open_there(const Opening& o, const std::shared_ptr<Node>& node, bool slash, uint32_t& file, uint32_t& information) {
    const Wish& w = o.w;
    if (node->delete_pending) return kStatusDeletePending;
    if (w.disposition == kCreate) return kStatusObjectNameCollision;
    if (node->directory) {
        if (w.options & kNonDirectoryFile) return kStatusFileIsADirectory;
        if (!opens_only(w)) return kStatusObjectNameCollision;
        if (w.options & kDeleteOnClose && node->path == "\\") return kStatusCannotDelete;
    } else if (slash || w.options & kDirectoryFile) return kStatusNotADirectory;
    const bool overwrites = !opens_only(w);
    if (node->attributes & kReadOnly && o.v.kind != Volume::Kind::Disc) {
        if (w.options & kDeleteOnClose) return kStatusCannotDelete;
        if (!node->directory && (overwrites || o.access & (kWriteData | kAppendData))) return kStatusAccessDenied;
    }
    if (const NtStatus status = may_share(o, *node); status != kStatusSuccess) return status;
    if (overwrites || o.access & (kReadData | kWriteData | kAppendData | kExecute)) {
        if (const NtStatus status = open_host_file(*node); status != kStatusSuccess) return status;
    }
    information = kOpened;
    if (overwrites) {
        if (const NtStatus status = set_size(o.k, *node, 0); status != kStatusSuccess) return status;
        set_fresh(o, *node);
        if (w.disposition == kSupersede) node->creation = node->write;
        drop_marks(o.v, node->path);
        if (const NtStatus status = room_for(o, *node); status != kStatusSuccess) return status;
        information = w.disposition == kSupersede ? kSuperseded : kOverwritten;
    }
    return make_file(o, node, file);
}

NtStatus create_there(const Opening& o, const std::string& path, bool slash, uint32_t& file, uint32_t& information) {
    const bool directory = o.w.options & kDirectoryFile;
    if (slash && !directory) return kStatusObjectNameInvalid;
    const auto node = std::make_shared<Node>(o.v, path);
    node->directory = directory;
    if (const NtStatus status = room_for(o, *node); status != kStatusSuccess) return status;
    if (directory) {
        if (!take_clusters(o.k, o.v, 0, 1)) return kStatusDiskFull;
        if (const nue_result r = nue_vfs_create_directory(host_path(o.v, path).c_str()); NUE_FAILED(r)) {
            take_clusters(o.k, o.v, 1, 0);
            return status_of(r);
        }
    } else if (const NtStatus status = open_host_file(*node, true); status != kStatusSuccess) return status;
    drop_marks(o.v, path);                                          // of one that was there before, and went without the title
    set_fresh(o, *node);
    node->creation = node->write;
    information = kCreated;
    return make_file(o, node, file);
}
}  // namespace

int64_t now(Kernel& k) { return rounded_date(int64_t(k.system_time())); }

NtStatus find_place(Kernel& k, const ObjectAttributes& attributes, Volume*& v, std::string& path) {
    std::string name;
    uint32_t root = 0;
    if (const NtStatus status = k.objects.path_of(attributes, name, root); status != kStatusSuccess) return status;
    if (root) {                                                     // behind a directory that is open
        const OpenFile* const related = k.objects.host<OpenFile>(root);
        if (!related) return kStatusInvalidDeviceRequest;
        const Node& node = *related->node;
        if (related->dismounts != node.volume->dismounts) return kStatusVolumeDismounted;
        if (!node.directory && !node.path.empty()) return kStatusInvalidParameter;
        if (node.delete_pending) return kStatusDeletePending;
        v = node.volume;
        path = name.empty() ? node.path : (node.path == "\\" ? std::string() : node.path) + name;
        return kStatusSuccess;
    }
    uint32_t device = 0;
    if (const NtStatus status = k.objects.find_path(name, ObjectType::Any, device, &path); status != kStatusSuccess) return status;
    if (k.objects.type(device) != ObjectType::Device) return kStatusObjectTypeMismatch;
    v = k.state<Drives>().of_device(device);
    if (v) return kStatusSuccess;
    k.log_once("xboxkrnl: a file is opened on " + k.objects.name_of(device) + ", a device of the title's own. Only requests (IRP) reach those");
    return kStatusNoSuchDevice;
}

NtStatus open_file(Kernel& k, const ObjectAttributes& attributes, const Wish& w, uint32_t& file, uint32_t& information) {
    Volume* v = nullptr;
    std::string path;
    if (const NtStatus status = find_place(k, attributes, v, path); status != kStatusSuccess) return status;
    const Opening o{k, *v, w, without_generic(w.access)};
    const bool disc = v->kind == Volume::Kind::Disc;
    if (w.options & kOpenByFileId) return kStatusNotImplemented;
    if (uint64_t(w.allocation) >> 32) return kStatusInvalidParameter;       // FATX ends there
    if (disc && (o.access & kChanges || !opens_only(w) || w.options & kDeleteOnClose)) return kStatusAccessDenied;
    std::shared_ptr<Node> node;
    if (path.empty()) {
        node_at(k, *v, path, node);
        return open_volume(o, node, file, information);
    }
    if (v->kind == Volume::Kind::Raw || !recognized(k, *v)) return kStatusUnrecognizedVolume;
    if (const NtStatus status = check_path(*v, path); status != kStatusSuccess) return status;
    const bool slash = path.size() > 1 && path.back() == '\\';
    if (slash) path.pop_back();
    if (w.flags & kOpenTargetDirectory) {                           // for a file that is going to get this name: the directory, and whether the name is taken
        if (path == "\\") return kStatusInvalidParameter;
        const NtStatus status = node_at(k, *v, path, node);
        if (status == kStatusObjectPathNotFound) return status;
        node_at(k, *v, std::string(parent_of(path)), node);
        if (const NtStatus shared = may_share(o, *node); shared != kStatusSuccess) return shared;
        information = status == kStatusSuccess ? kExists : kDoesNotExist;
        return make_file(o, node, file);
    }
    const NtStatus status = node_at(k, *v, path, node);
    if (status == kStatusSuccess) return open_there(o, node, slash, file, information);
    if (status != kStatusObjectNameNotFound || w.disposition == kOpen || w.disposition == kOverwrite || disc) return status;
    return create_there(o, path, slash, file, information);
}

NtStatus directory_there(Kernel& k, uint32_t device, const std::string& given) {
    Volume* const v = k.state<Drives>().of_device(device);
    if (!v) return kStatusInvalidParameter;
    std::string path = given;
    if (v->kind == Volume::Kind::Raw || !recognized(k, *v)) return kStatusUnrecognizedVolume;
    if (const NtStatus status = check_path(*v, path); status != kStatusSuccess) return status;
    std::shared_ptr<Node> node;
    const NtStatus status = node_at(k, *v, path, node);
    return status != kStatusSuccess ? status : node->directory ? kStatusSuccess : kStatusNotADirectory;
}

namespace {
NtStatus IoCreateFile(X86Context& ctx, Guest<uint32_t> handle, uint32_t access, Guest<ObjectAttributes> attributes, Guest<IoStatusBlock> status_block, Guest<int64_t> allocation,
                      uint32_t file_attributes, uint32_t share, uint32_t disposition, uint32_t options, uint32_t flags) {
    Kernel& k = Kernel::of(ctx);
    const Wish w{access, file_attributes, share, disposition, options & kAllOptions, flags, allocation ? *k.ptr(allocation) : 0};
    if (!attributes || w.disposition > kOverwriteIf || (flags & kCheckParameters && !good_parameters({access, file_attributes, share, disposition, options, flags, w.allocation}))) return kStatusInvalidParameter;
    uint32_t file = 0, information = 0;
    const NtStatus status = open_file(k, *k.ptr(attributes), w, file, information);
    if (status != kStatusSuccess) return status;
    k.ptr<FileObject>(file)->Flags |= kHandleCreated;
    *k.ptr(handle) = k.objects.open(file);
    k.objects.dereference(file);
    *k.ptr(status_block) = {kStatusSuccess, information};
    return kStatusSuccess;
}
NtStatus NtCreateFile(X86Context& ctx, Guest<uint32_t> handle, uint32_t access, Guest<ObjectAttributes> attributes, Guest<IoStatusBlock> status_block, Guest<int64_t> allocation,
                      uint32_t file_attributes, uint32_t share, uint32_t disposition, uint32_t options) {
    return IoCreateFile(ctx, handle, access, attributes, status_block, allocation, file_attributes, share, disposition, options, 0);
}
NtStatus NtOpenFile(X86Context& ctx, Guest<uint32_t> handle, uint32_t access, Guest<ObjectAttributes> attributes, Guest<IoStatusBlock> status_block, uint32_t share, uint32_t options) {
    return IoCreateFile(ctx, handle, access, attributes, status_block, {}, 0, share, kOpen, options, 0);
}
NtStatus NtDeleteFile(X86Context& ctx, Guest<ObjectAttributes> attributes) {
    Kernel& k = Kernel::of(ctx);
    if (!attributes) return kStatusInvalidParameter;
    uint32_t file = 0, information = 0;
    const NtStatus status = open_file(k, *k.ptr(attributes), {.access = kDelete, .share = kShareAll, .options = kDeleteOnClose | kOpenForBackup}, file, information);
    if (status != kStatusSuccess) return status;
    OpenFile& open = *k.objects.host<OpenFile>(file);
    const bool full = open.node->directory && !empty_directory(*open.node);
    if (full) open.delete_on_close = false;
    k.objects.dereference(file);                                    // the end of it, and of the file with it
    return full ? kStatusDirectoryNotEmpty : kStatusSuccess;
}
}  // namespace

void add_creation(Exports& e) {
    NUE_XBOX_EXPORT(e, IoCreateFile);
    NUE_XBOX_EXPORT(e, NtCreateFile);
    NUE_XBOX_EXPORT(e, NtOpenFile);
    NUE_XBOX_EXPORT(e, NtDeleteFile);
}

}  // namespace nue::legacy::xbox::system::io
