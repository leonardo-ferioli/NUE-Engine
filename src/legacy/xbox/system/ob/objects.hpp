// The object manager: objects with a type, a count of references, handles, and names in directories. An object's body lies in guest memory, behind the 16 bytes of the
// kernel's OBJECT_HEADER, because the game may hold a pointer to it (ObReferenceObjectByHandle) and wait on it; what only the host knows of it is kept here.
//
// objects.cpp has the objects, their types, references and handles; names.cpp the names.
#pragma once
#include "nue_legacy/xbox/kernel_types.hpp"

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>

namespace nue::legacy::xbox::system {

class Kernel;

// By the variable the kernel exports for each: ExEventObjectType and so on. The game passes the address of that variable. A driver of the title may have a type of its own: its
// value here is the address of the title's OBJECT_TYPE.
enum class ObjectType : uint32_t { Any = 0, Event = 16, Mutant = 22, Semaphore = 30, Timer = 31, IoCompletion = 64, Device = 70, File = 71, Directory = 240, SymbolicLink = 249, Thread = 259 };

// OBJECT_ATTRIBUTES.Attributes
enum : uint32_t { kObjectPermanent = 0x10, kObjectOpenIf = 0x80 };

class Objects {
public:
    explicit Objects(Kernel& kernel) : kernel_(kernel) {}

    // A new object with one reference, the caller's; its body is zeroed. `host` lives as long as the object.
    uint32_t create(ObjectType type, uint32_t body_bytes, std::shared_ptr<void> host = nullptr);
    // Makes an object of a body that is there already, as threads have (Processor::create). It is not freed at the end.
    void adopt(ObjectType type, uint32_t body, std::shared_ptr<void> host = nullptr);
    template <class T> T* host(uint32_t body) { const auto o = objects_.find(body); return o == objects_.end() ? nullptr : static_cast<T*>(o->second.host.get()); }
    ObjectType type(uint32_t body) const;                                       // Any: not an object
    uint32_t type_address(ObjectType type);                                     // of the exported variable
    ObjectType type_at(uint32_t address);                                       // the other way round

    void reference(uint32_t body);
    void dereference(uint32_t body);                                            // the last one ends it
    // Called when the last reference of an object of that type goes, before its memory does. One function for each type, set by the folder the type belongs to: io/ for
    // files, ke/ for timers and completion ports, ps/ for threads.
    void on_delete(ObjectType type, std::function<void(uint32_t body)> f) { on_delete_[type] = std::move(f); }
    // Called when the last handle of an object of that type is closed. Somebody may hold a pointer to it still: a file is over for the others now, and its memory goes later.
    void on_close(ObjectType type, std::function<void(uint32_t body)> f) { on_close_[type] = std::move(f); }
    // The DISPATCHER_HEADER that a wait on the object looks at: the body itself, or the event inside a file. 0: a wait on it ends at once (devices, directories, links).
    uint32_t waitable(uint32_t body) const;

    // ---- handles: multiples of 4. The pseudo handle 0xFFFFFFFE is the current thread
    uint32_t open(uint32_t body);                                               // a new handle, which has a reference of its own
    NtStatus find(uint32_t handle, ObjectType type, uint32_t& body);            // without a reference: for the time of a call
    NtStatus close(uint32_t handle);

    // ---- names. Paths begin with '\' and ignore case; `\??\` is the directory of the drive letters. A name holds a reference. It goes with the last handle, unless the
    // object is permanent: the kernel's own are, and what is created with OBJ_PERMANENT.
    // Inserts an object under the name in the attributes and gives a handle. Without a name: only the handle. kStatusObjectNameExists with OBJ_OPENIF (0x80) when an object
    // of that type has the name: `body` is then that one. The caller's reference is consumed, whatever the answer. `references`: that many more for the caller.
    NtStatus insert(uint32_t& body, const ObjectAttributes* attributes, uint32_t& handle, uint32_t references = 0);
    NtStatus insert_path(uint32_t body, std::string_view path);                 // for the kernel's own: permanent. Takes a reference
    NtStatus remove_path(std::string_view path);
    void make_temporary(uint32_t body);                                         // no longer permanent: without a handle its name goes at once
    // Resolves symbolic links on the way, and the last one too unless links are what is looked for. When a part of the path is a device, `rest` is what follows it: a path in
    // its file system, with the '\' in front.
    NtStatus find_path(std::string_view path, ObjectType type, uint32_t& body, std::string* rest = nullptr);
    std::string full_path(const ObjectAttributes& attributes);                  // with its root directory: a handle, -3 (`\??\`) or -4 (`\Win32NamedObjects\`). "": a wrong one
    // The same with the reason. A root that is an open file is in `file`, and the path begins behind it.
    NtStatus path_of(const ObjectAttributes& attributes, std::string& path, uint32_t& file);
    std::string name_of(uint32_t body) const;
    const std::map<std::string, uint32_t>& names() const { return names_; }     // by path in lower case: for listing a directory
    static std::string key(std::string_view path);                              // a path as names() has it

    // Where a path leads: the object, its own path, and what follows a device. When nothing has the name: kStatusObjectNameNotFound with the path that it would have, or
    // kStatusObjectPathNotFound when a directory on the way is missing.
    struct Place { uint32_t body = 0; std::string path, rest; };
    NtStatus look_up(std::string_view path, bool through_last_link, Place& place);

private:
    struct Object { ObjectType type; uint32_t references; std::shared_ptr<void> host; std::string path; bool owned; uint32_t handles; bool permanent; };
    static constexpr uint32_t kHeader = 16;
    void show(uint32_t body, const Object& o);                                  // in the OBJECT_HEADER, where the title may look
    void attach(uint32_t body, const std::string& path, bool permanent);
    void detach(uint32_t body);
    void last_handle(uint32_t body);

    Kernel& kernel_;
    std::unordered_map<uint32_t, Object> objects_;                              // by body
    std::unordered_map<uint32_t, uint32_t> handles_;
    std::map<std::string, uint32_t> names_;
    std::map<ObjectType, std::function<void(uint32_t body)>> on_delete_, on_close_;
    uint32_t next_handle_ = 4;
};

// The host side of a symbolic link.
struct SymbolicLink { std::string target; };

}  // namespace nue::legacy::xbox::system
