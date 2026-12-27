#include "kernel.hpp"

namespace nue::legacy::xbox::system {
namespace {
std::string lower(std::string_view s) {
    std::string r(s);
    for (char& c : r) if (c >= 'A' && c <= 'Z') c = char(c + 32);
    while (r.size() > 1 && r.back() == '\\') r.pop_back();
    return r;
}
struct Header { int32_t PointerCount, HandleCount; uint32_t Type, Flags; };
}  // namespace

uint32_t Objects::create(ObjectType type, uint32_t body_bytes, std::shared_ptr<void> host) {
    const uint32_t header = kernel_.allocate(kHeader + body_bytes);
    if (!header) return 0;
    *kernel_.ptr<Header>(header) = {1, 0, type_address(type), 0};
    objects_[header + kHeader] = {type, 1, std::move(host), {}, true};
    return header + kHeader;
}
void Objects::adopt(ObjectType type, uint32_t body, std::shared_ptr<void> host) { objects_[body] = {type, 1, std::move(host), {}, false}; }
ObjectType Objects::type(uint32_t body) const { const auto o = objects_.find(body); return o == objects_.end() ? ObjectType::Any : o->second.type; }
uint32_t Objects::type_address(ObjectType type) { return type == ObjectType::Any ? 0 : kernel_.bridge.exports().address(uint32_t(type)); }
ObjectType Objects::type_at(uint32_t address) {
    for (const ObjectType t : {ObjectType::Event, ObjectType::Mutant, ObjectType::Semaphore, ObjectType::Timer, ObjectType::IoCompletion, ObjectType::Device, ObjectType::File, ObjectType::Directory,
                               ObjectType::SymbolicLink, ObjectType::Thread}) if (type_address(t) == address) return t;
    return ObjectType::Any;
}

uint32_t Objects::waitable(uint32_t body) const {
    switch (type(body)) {
        case ObjectType::File: return body + uint32_t(offsetof(FileObject, Event));
        case ObjectType::Device: case ObjectType::Directory: case ObjectType::SymbolicLink: return 0;
        default: return body;                                                   // also what is not an object: an event in the title's own memory
    }
}

void Objects::reference(uint32_t body) { if (const auto o = objects_.find(body); o != objects_.end()) ++o->second.references; }
void Objects::dereference(uint32_t body) {
    const auto o = objects_.find(body);
    if (o == objects_.end() || --o->second.references) return;
    o->second.references = 1;                                                   // on_delete may look at it, and take and give back references
    if (const auto f = on_delete_.find(o->second.type); f != on_delete_.end() && f->second) f->second(body);
    const Object gone = std::move(objects_.at(body));
    objects_.erase(body);
    if (gone.owned) kernel_.free(body - kHeader);
}

uint32_t Objects::open(uint32_t body) {
    reference(body);
    const uint32_t handle = next_handle_;
    next_handle_ += 4;
    handles_[handle] = body;
    if (const auto o = objects_.find(body); o != objects_.end() && o->second.owned) ++kernel_.ptr<Header>(body - kHeader)->HandleCount;
    return handle;
}
NtStatus Objects::find(uint32_t handle, ObjectType type, uint32_t& body) {
    if (handle == 0xFFFFFFFE) body = kernel_.processor().current().kthread;
    else {
        const auto h = handles_.find(handle & ~3u);
        if (h == handles_.end()) return kStatusInvalidHandle;
        body = h->second;
    }
    return type == ObjectType::Any || this->type(body) == type ? kStatusSuccess : kStatusObjectTypeMismatch;
}
NtStatus Objects::close(uint32_t handle) {
    const auto h = handles_.find(handle & ~3u);
    if (h == handles_.end()) return kStatusInvalidHandle;
    const uint32_t body = h->second;
    handles_.erase(h);
    if (const auto o = objects_.find(body); o != objects_.end() && o->second.owned) --kernel_.ptr<Header>(body - kHeader)->HandleCount;
    dereference(body);
    return kStatusSuccess;
}

std::string Objects::full_path(const ObjectAttributes& a) {
    const std::string_view name = kernel_.text(a.ObjectName);
    if (a.RootDirectory == 0xFFFFFFFD) return "\\??\\" + std::string(name);
    if (a.RootDirectory == 0xFFFFFFFC) return "\\BaseNamedObjects\\" + std::string(name);
    if (!a.RootDirectory) return std::string(name);
    uint32_t root;
    if (find(a.RootDirectory, ObjectType::Any, root) != kStatusSuccess) return {};
    return name_of(root) + (name.empty() ? "" : "\\") + std::string(name);
}
std::string Objects::name_of(uint32_t body) const { const auto o = objects_.find(body); return o == objects_.end() ? std::string() : o->second.path; }

NtStatus Objects::insert_path(uint32_t body, std::string_view path) {
    if (path.empty() || path[0] != '\\') return kStatusObjectNameInvalid;
    if (!names_.emplace(lower(path), body).second) return kStatusObjectNameCollision;
    reference(body);
    objects_.at(body).path = path;
    return kStatusSuccess;
}
NtStatus Objects::remove_path(std::string_view path) {
    const auto n = names_.find(lower(path));
    if (n == names_.end()) return kStatusObjectNameNotFound;
    const uint32_t body = n->second;
    names_.erase(n);
    dereference(body);
    return kStatusSuccess;
}
NtStatus Objects::insert(uint32_t& body, const ObjectAttributes* attributes, uint32_t& handle) {
    handle = 0;
    NtStatus status = kStatusSuccess;
    if (attributes && attributes->ObjectName && !kernel_.text(attributes->ObjectName).empty()) {
        const std::string path = full_path(*attributes);
        status = insert_path(body, path);
        if (status == kStatusObjectNameCollision && attributes->Attributes & 0x80) {
            const uint32_t there = names_.at(lower(path));
            const bool same = type(there) == type(body);
            dereference(body);
            if (!same) return kStatusObjectTypeMismatch;
            body = there;
            handle = open(body);
            return kStatusObjectNameExists;
        }
        if (status != kStatusSuccess) { dereference(body); return status; }
    }
    handle = open(body);
    dereference(body);                                                          // the caller's; the handle has one
    return status;
}
NtStatus Objects::find_path(std::string_view given, ObjectType type, uint32_t& body, std::string* rest) {
    std::string path(given);
    for (int links = 0; links < 16; ++links) {
        const std::string key = lower(path);
        bool followed = false;
        for (size_t end = key.size();; end = key.rfind('\\', end - 1)) {        // the longest part of the path that has a name
            if (end == 0 || end == std::string::npos) return kStatusObjectNameNotFound;
            const auto n = names_.find(key.substr(0, end));
            if (n == names_.end()) continue;
            const std::string after = path.substr(std::min(end, path.size()));
            const ObjectType found = this->type(n->second);
            if (found == ObjectType::SymbolicLink && !(type == ObjectType::SymbolicLink && after.empty())) {
                path = host<SymbolicLink>(n->second)->target + after;
                followed = true;
                break;
            }
            if (!after.empty() && found != ObjectType::Device) return kStatusObjectNameNotFound;
            if (!after.empty() && !rest) return kStatusObjectNameNotFound;
            if (type != ObjectType::Any && found != type) return kStatusObjectTypeMismatch;
            body = n->second;
            if (rest) *rest = after;
            return kStatusSuccess;
        }
        if (!followed) break;
    }
    return kStatusObjectNameNotFound;
}

}  // namespace nue::legacy::xbox::system
