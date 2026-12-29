// What a file says of itself. The rules for classes and lengths are the kernel's, the same for every file system: a class that cannot be asked for comes before a short buffer, and
// both before the handle.
#include "io/files.hpp"
#include "io/requests.hpp"

#include <algorithm>
#include <cstring>

namespace nue::legacy::xbox::system::io {
namespace {
// The shortest buffer for each class; 0: not one to ask for
constexpr uint8_t kShortest[kFileClasses] = {
    0, 0, 0, 0, sizeof(BasicInformation), sizeof(StandardInformation), 8, 4, 0, sizeof(NameInformation), 0, 0, 0, 0, 8, 0, 4, 4, sizeof(AllInformation), 0, 0, sizeof(NameInformation), 24,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, sizeof(NetworkOpenInformation), 8, 0,
};
constexpr uint32_t kUpToName = uint32_t(offsetof(NameInformation, Name));

BasicInformation basic(const Node& n) { return {n.creation, n.access, n.write, n.write, shown_attributes(n), 0}; }
StandardInformation standard(const Node& n) { return {int64_t(clusters(n.size) * kCluster), int64_t(n.size), 1, n.delete_pending, n.directory, {}}; }
uint32_t mode(const OpenFile& o) { return o.options & (kWriteThrough | kSequentialOnly | kNoBuffering | kSynchronousAlert | kSynchronousNonalert | kDeleteOnClose); }
int64_t number(const Node& n) {                                     // the same for the same file, whoever asks
    uint64_t hash = 0xCBF29CE484222325;
    for (const char c : Objects::key(n.path)) hash = (hash ^ uint8_t(c)) * 0x100000001B3;
    return int64_t(hash >> 1);
}

template <class T> NtStatus give(uint8_t* to, const T& value, uint32_t bytes, uint32_t& written) {
    std::memcpy(to, &value, bytes);
    written = bytes;
    return kStatusSuccess;
}
template <class T> NtStatus give(uint8_t* to, const T& value, uint32_t& written) { return give(to, value, uint32_t(sizeof(T)), written); }

NtStatus query(Kernel& k, uint32_t file, uint32_t what, uint8_t* to, uint32_t bytes, uint32_t& written) {
    const FileObject& f = *k.ptr<FileObject>(file);
    const OpenFile& o = *k.objects.host<OpenFile>(file);
    const Node& n = *o.node;
    if (o.closed) return kStatusFileClosed;                         // by a pointer that outlives the handles
    if (n.path.empty() && what != kFilePosition) return kStatusInvalidParameter;            // a volume has only a place where it is read
    switch (what) {
        case kFileBasic: return give(to, basic(n), written);
        case kFileStandard: return give(to, standard(n), written);
        case kFileInternal: return give(to, number(n), written);
        case kFileEa: return give(to, uint32_t(0), written);
        case kFilePosition: return give(to, f.CurrentByteOffset, written);
        case kFileMode: return give(to, mode(o), written);
        case kFileAlignment: return give(to, uint32_t(0), written);         // the disk's controller takes any address
        case kFileNetworkOpen: return give(to, NetworkOpenInformation{n.creation, n.access, n.write, n.write, int64_t(clusters(n.size) * kCluster), int64_t(n.size), shown_attributes(n), 0}, written);
        case kFileAttributeTag: { const uint32_t tag[2] = {shown_attributes(n), 0}; return give(to, tag, written); }
        case kFileAlternateName: return kStatusObjectNameNotFound;  // there are no short names
        case kFileName: case kFileAll: break;
        default: return kStatusInvalidParameter;                    // kFileStream: no streams
    }
    const uint32_t before = what == kFileAll ? uint32_t(offsetof(AllInformation, Name)) : 0, length = uint32_t(n.path.size());
    if (before) {
        const AllInformation all{basic(n), standard(n), number(n), 0, o.access, f.CurrentByteOffset, mode(o), 0, {}};
        std::memcpy(to, &all, before);
    }
    std::memcpy(to + before, &length, sizeof(length));
    const uint32_t fits = std::min(length, bytes - before - kUpToName);
    std::memcpy(to + before + kUpToName, n.path.data(), fits);
    written = before + kUpToName + fits;
    return fits < length ? kStatusBufferOverflow : kStatusSuccess;
}

NtStatus NtQueryInformationFile(X86Context& ctx, uint32_t handle, Guest<IoStatusBlock> status_block, uint32_t buffer, uint32_t bytes, uint32_t what) {
    Kernel& k = Kernel::of(ctx);
    if (what >= kFileClasses || !kShortest[what]) return kStatusInvalidInfoClass;
    if (bytes < kShortest[what]) return kStatusInfoLengthMismatch;
    std::shared_ptr<Request> r;
    if (const NtStatus status = begin(k, handle, 0, 0, 0, status_block.address, 0, r); status != kStatusSuccess) return status;
    uint32_t written = 0;
    const NtStatus status = query(k, r->file, what, k.ptr<uint8_t>(buffer), bytes, written);
    return answer(*r, status, written);
}
NtStatus IoQueryFileInformation(X86Context& ctx, uint32_t file, uint32_t what, uint32_t bytes, uint32_t buffer, Guest<uint32_t> written) {      // a driver: by pointer, and nobody checks
    Kernel& k = Kernel::of(ctx);
    if (!k.objects.host<OpenFile>(file) || k.objects.type(file) != ObjectType::File) return kStatusInvalidDeviceRequest;
    if (what >= kFileClasses || !kShortest[what]) return kStatusInvalidInfoClass;
    if (bytes < kShortest[what]) return kStatusInfoLengthMismatch;
    uint32_t n = 0;
    const NtStatus status = query(k, file, what, k.ptr<uint8_t>(buffer), bytes, n);
    if (written) *k.ptr(written) = n;
    return status;
}

// By name, without a handle: how a title asks whether a file is there.
NtStatus NtQueryFullAttributesFile(X86Context& ctx, Guest<ObjectAttributes> attributes, Guest<NetworkOpenInformation> to) {
    Kernel& k = Kernel::of(ctx);
    if (!attributes) return kStatusInvalidParameter;
    uint32_t file = 0, information = 0, written = 0;
    const NtStatus opened = open_file(k, *k.ptr(attributes), {.access = kReadAttributes, .share = kShareAll, .options = kOpenForBackup}, file, information);
    if (opened != kStatusSuccess) return opened;
    const NtStatus status = query(k, file, kFileNetworkOpen, k.ptr<uint8_t>(to.address), sizeof(NetworkOpenInformation), written);
    k.objects.dereference(file);
    return status;
}
}  // namespace

// What the title is told: FATX has a word for "none".
uint32_t shown_attributes(const Node& n) {
    const uint32_t a = n.attributes | (n.directory ? kDirectory : 0u);
    return a ? a : kNormal;
}

void add_information(Exports& e) {
    NUE_XBOX_EXPORT(e, NtQueryInformationFile);
    NUE_XBOX_EXPORT(e, IoQueryFileInformation);
    NUE_XBOX_EXPORT(e, NtQueryFullAttributesFile);
}

}  // namespace nue::legacy::xbox::system::io
