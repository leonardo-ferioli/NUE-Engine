#include "ob/ob.hpp"

namespace nue::legacy::xbox::system {
namespace {
// OBJECT_HEADER, which lies in front of the body. Flags: 1 it has a name, 2 it is permanent.
struct Header { int32_t PointerCount, HandleCount; uint32_t Type, Flags; };
constexpr ObjectType kKnown[] = {ObjectType::Event, ObjectType::Mutant, ObjectType::Semaphore, ObjectType::Timer, ObjectType::IoCompletion, ObjectType::Device, ObjectType::File,
                                 ObjectType::Directory, ObjectType::SymbolicLink, ObjectType::Thread};
// The numbers of the kernel's own types are ordinals of exports; no address of a title is as small.
bool of_the_title(ObjectType type) { return uint32_t(type) > loader::kMaxOrdinal; }
}  // namespace

// ---------------------------------------------------------------------------------------------------- types
uint32_t Objects::type_address(ObjectType type) {
    if (type == ObjectType::Any || of_the_title(type)) return uint32_t(type);
    return kernel_.bridge.exports().address(uint32_t(type));
}
ObjectType Objects::type_at(uint32_t address) {
    for (const ObjectType t : kKnown) if (type_address(t) == address) return t;
    return address > loader::kMaxOrdinal ? ObjectType(address) : ObjectType::Any;
}
ObjectType Objects::type(uint32_t body) const { const auto o = objects_.find(body); return o == objects_.end() ? ObjectType::Any : o->second.type; }

uint32_t Objects::waitable(uint32_t body) const {
    const ObjectType t = type(body);
    switch (t) {
        case ObjectType::File: return body + uint32_t(offsetof(FileObject, Event));
        case ObjectType::Device: case ObjectType::Directory: case ObjectType::SymbolicLink: return 0;
        default: break;
    }
    if (!of_the_title(t)) return body;                                          // also what is not an object: an event in the title's own memory
    const uint32_t header = kernel_.ptr<ob::ObjectTypeBody>(uint32_t(t))->Default;     // from the object on, or the address of something else
    return header < kRamBegin ? body + header : header;
}

// ---------------------------------------------------------------------------------------------------- objects
uint32_t Objects::create(ObjectType type, uint32_t body_bytes, std::shared_ptr<void> host) {
    uint32_t header = 0;
    if (of_the_title(type)) {
        const ob::ObjectTypeBody t = *kernel_.ptr<ob::ObjectTypeBody>(uint32_t(type));
        if (t.Allocate) header = x86::call_guest(kernel_.processor().current().ctx, t.Allocate, {kHeader + body_bytes, t.Tag});
        if (header) std::memset(kernel_.ptr<uint8_t>(header), 0, kHeader + body_bytes);
    } else header = kernel_.allocate(kHeader + body_bytes);
    if (!header) return 0;
    const uint32_t body = header + kHeader;
    Object& o = objects_[body] = {type, 1, std::move(host), {}, true, 0, false};
    show(body, o);
    return body;
}
void Objects::adopt(ObjectType type, uint32_t body, std::shared_ptr<void> host) { objects_[body] = {type, 1, std::move(host), {}, false, 0, false}; }

void Objects::show(uint32_t body, const Object& o) {
    if (o.owned) *kernel_.ptr<Header>(body - kHeader) = {int32_t(o.references), int32_t(o.handles), type_address(o.type), (o.path.empty() ? 0u : 1u) | (o.permanent ? 2u : 0u)};
}

void Objects::reference(uint32_t body) {
    const auto o = objects_.find(body);
    if (o == objects_.end()) return;
    ++o->second.references;
    show(body, o->second);
}
void Objects::dereference(uint32_t body) {
    const auto o = objects_.find(body);
    if (o == objects_.end()) return;
    if (--o->second.references) return show(body, o->second);
    o->second.references = 1;                                                   // on_delete may look at it, and take and give back references
    show(body, o->second);
    const ObjectType type = o->second.type;
    if (of_the_title(type)) {
        if (const uint32_t f = kernel_.ptr<ob::ObjectTypeBody>(uint32_t(type))->Delete) x86::call_guest(kernel_.processor().current().ctx, f, {body});
    } else if (const auto f = on_delete_.find(type); f != on_delete_.end() && f->second) f->second(body);
    const Object gone = std::move(objects_.at(body));
    objects_.erase(body);
    if (!gone.owned) return;
    const uint32_t free = of_the_title(type) ? kernel_.ptr<ob::ObjectTypeBody>(uint32_t(type))->Free : 0;
    if (free) x86::call_guest(kernel_.processor().current().ctx, free, {body - kHeader});
    else kernel_.free(body - kHeader);
}

// ---------------------------------------------------------------------------------------------------- handles
uint32_t Objects::open(uint32_t body) {
    const uint32_t handle = next_handle_;
    next_handle_ += 4;
    handles_[handle] = body;
    if (const auto o = objects_.find(body); o != objects_.end()) {
        ++o->second.references;
        ++o->second.handles;
        show(body, o->second);
    }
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
    const auto o = objects_.find(body);
    if (o == objects_.end()) return kStatusSuccess;
    if (of_the_title(o->second.type)) {                                         // it hears of every handle, with how many there were
        const uint32_t f = kernel_.ptr<ob::ObjectTypeBody>(uint32_t(o->second.type))->Close;
        if (f) x86::call_guest(kernel_.processor().current().ctx, f, {body, objects_.at(body).handles});
    }
    if (!--objects_.at(body).handles) last_handle(body);
    dereference(body);
    return kStatusSuccess;
}
void Objects::last_handle(uint32_t body) {
    const ObjectType type = objects_.at(body).type;
    if (const auto f = on_close_.find(type); f != on_close_.end() && f->second) f->second(body);
    if (!objects_.at(body).permanent) detach(body);
}

}  // namespace nue::legacy::xbox::system
