// Directories of names, and what is in them: XAPI finds the drives that exist by listing `\??`.
#include "ob/ob.hpp"

namespace nue::legacy::xbox::system::ob {
namespace {
struct DirectoryInformation { AnsiString Name; uint32_t Type; };    // the characters follow, with a zero

NtStatus NtCreateDirectoryObject(X86Context& ctx, Guest<uint32_t> handle, Guest<ObjectAttributes> attributes) {
    Kernel& k = Kernel::of(ctx);
    *k.ptr(handle) = 0;
    uint32_t body = k.objects.create(ObjectType::Directory, kDirectoryBytes), h = 0;
    if (!body) return kStatusInsufficientResources;
    const NtStatus status = k.objects.insert(body, k.ptr(attributes), h);
    *k.ptr(handle) = h;
    return status;
}
NtStatus NtOpenDirectoryObject(X86Context& ctx, Guest<uint32_t> handle, Guest<ObjectAttributes> attributes) {
    return open_by_name(Kernel::of(ctx), attributes, ObjectType::Directory, handle);
}

// One entry for each call. `context` counts them; it goes on also when the buffer was too small for the name, or whoever loops until the end would never get there.
NtStatus NtQueryDirectoryObject(X86Context& ctx, uint32_t handle, uint32_t buffer, uint32_t bytes, uint8_t restart, Guest<uint32_t> context, Guest<uint32_t> returned) {
    Kernel& k = Kernel::of(ctx);
    uint32_t body = 0;
    if (const NtStatus status = k.objects.find(handle, ObjectType::Directory, body); status != kStatusSuccess) return status;
    uint32_t& next = *k.ptr(context);
    if (restart) next = 0;
    if (returned) *k.ptr(returned) = 0;
    const std::string own = k.objects.name_of(body);
    if (own.empty()) return kStatusNoMoreEntries;
    const std::string inside = own == "\\" ? own : Objects::key(own) + '\\';
    uint32_t n = 0;
    for (auto entry = k.objects.names().lower_bound(inside); entry != k.objects.names().end() && entry->first.starts_with(inside); ++entry) {
        if (entry->first == inside || entry->first.find('\\', inside.size()) != std::string::npos || n++ != next) continue;
        ++next;
        const std::string name = k.objects.name_of(entry->second).substr(inside.size());       // with its capitals
        const uint32_t needed = uint32_t(sizeof(DirectoryInformation) + name.size()) + 1;
        if (returned) *k.ptr(returned) = needed;
        if (bytes < needed) return kStatusBufferTooSmall;
        const uint32_t text = buffer + uint32_t(sizeof(DirectoryInformation));
        *k.ptr<DirectoryInformation>(buffer) = {{uint16_t(name.size()), uint16_t(name.size() + 1), text}, k.objects.type_address(k.objects.type(entry->second))};
        std::memcpy(k.ptr<char>(text), name.c_str(), name.size() + 1);
        return kStatusSuccess;
    }
    return kStatusNoMoreEntries;
}
}  // namespace

// What is there before a title runs: the root, the drive letters, the devices, and the names that XAPI's events and mutexes get.
void add_directories(Kernel& k) {
    for (const char* const path : {"\\", kDosDevices, "\\Device", kNamedObjects}) {
        const uint32_t body = k.objects.create(ObjectType::Directory, kDirectoryBytes);
        k.objects.insert_path(body, path);
        k.objects.dereference(body);                                // the name keeps it
    }
    Exports& e = k.bridge.exports();
    NUE_XBOX_EXPORT(e, NtCreateDirectoryObject);
    NUE_XBOX_EXPORT(e, NtOpenDirectoryObject);
    NUE_XBOX_EXPORT(e, NtQueryDirectoryObject);
}

}  // namespace nue::legacy::xbox::system::ob
