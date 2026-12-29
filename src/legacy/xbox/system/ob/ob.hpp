// For the files of this folder: what they share, and the list of them.
#pragma once
#include "kernel.hpp"

#include <cstring>

namespace nue::legacy::xbox::system::ob {

// OBJECT_TYPE, as the variables ExEventObjectType... and a driver of the title have it.
struct ObjectTypeBody { uint32_t Allocate, Free, Close, Delete, Parse, Default, Tag; };
static_assert(sizeof(ObjectTypeBody) == 28);

// The directories that a root directory of -3 and of -4 names.
inline constexpr const char* kDosDevices = "\\??";
inline constexpr const char* kNamedObjects = "\\Win32NamedObjects";
inline constexpr NtStatus kStatusNoMoreEntries = NtStatus(0x8000001A);
inline constexpr uint32_t kDirectoryBytes = 44;                     // OBJECT_DIRECTORY: eleven chains, empty here. The names are on the host

// NtOpen...: an object that has a name already.
inline NtStatus open_by_name(Kernel& k, Guest<ObjectAttributes> attributes, ObjectType type, Guest<uint32_t> handle) {
    *k.ptr(handle) = 0;
    if (!attributes) return kStatusInvalidParameter;
    std::string path;
    uint32_t file = 0, body = 0;
    NtStatus status = k.objects.path_of(*k.ptr(attributes), path, file);
    if (status == kStatusSuccess && file) status = kStatusObjectTypeMismatch;
    if (status == kStatusSuccess) status = k.objects.find_path(path, type, body);
    if (status == kStatusSuccess) *k.ptr(handle) = k.objects.open(body);
    return status;
}

void add_references(Exports& e);        // by handle, by pointer, by name; NtClose, NtDuplicateObject
void add_creation(Exports& e);          // ObCreateObject, ObInsertObject, ObMakeTemporaryObject
void add_directories(Kernel& k);
void add_links(Exports& e);

}  // namespace nue::legacy::xbox::system::ob
