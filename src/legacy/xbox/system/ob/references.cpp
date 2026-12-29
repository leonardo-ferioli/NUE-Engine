// From a handle, a name or a pointer to an object, and back.
#include "ob/ob.hpp"

namespace nue::legacy::xbox::system::ob {
namespace {
constexpr uint32_t kCloseSource = 1;                                // DUPLICATE_CLOSE_SOURCE. 2, the same access, is all there is

// A pointer that is no object is left alone, with a line: on the console the count in front of it would change, whatever is there.
bool known(Kernel& k, uint32_t body, const char* function) {
    if (k.objects.type(body) != ObjectType::Any) return true;
    k.log_once(std::string("xboxkrnl: ") + function + ": there is no object at " + Kernel::hex(body));
    return false;
}

NtStatus ObReferenceObjectByHandle(X86Context& ctx, uint32_t handle, uint32_t type, Guest<uint32_t> object) {
    Kernel& k = Kernel::of(ctx);
    uint32_t body = 0;
    const NtStatus status = k.objects.find(handle, k.objects.type_at(type), body);
    if (status == kStatusSuccess) k.objects.reference(body);
    *k.ptr(object) = status == kStatusSuccess ? body : 0;
    return status;
}
NtStatus ObReferenceObjectByPointer(X86Context& ctx, uint32_t object, uint32_t type) {
    Kernel& k = Kernel::of(ctx);
    if (!known(k, object, "ObReferenceObjectByPointer") || k.objects.type(object) != k.objects.type_at(type)) return kStatusObjectTypeMismatch;
    k.objects.reference(object);
    return kStatusSuccess;
}
NtStatus ObReferenceObjectByName(X86Context& ctx, Guest<AnsiString> name, uint32_t, uint32_t type, uint32_t, Guest<uint32_t> object) {
    Kernel& k = Kernel::of(ctx);
    uint32_t body = 0;
    const NtStatus status = k.objects.find_path(k.text(name.address), k.objects.type_at(type), body);
    if (status == kStatusSuccess) k.objects.reference(body);
    *k.ptr(object) = status == kStatusSuccess ? body : 0;
    return status;
}

NtStatus ObOpenObjectByName(X86Context& ctx, Guest<ObjectAttributes> attributes, uint32_t type, uint32_t, Guest<uint32_t> handle) {
    Kernel& k = Kernel::of(ctx);
    return open_by_name(k, attributes, k.objects.type_at(type), handle);
}
NtStatus ObOpenObjectByPointer(X86Context& ctx, uint32_t object, uint32_t type, Guest<uint32_t> handle) {
    Kernel& k = Kernel::of(ctx);
    const bool good = known(k, object, "ObOpenObjectByPointer") && (!type || k.objects.type(object) == k.objects.type_at(type));
    *k.ptr(handle) = good ? k.objects.open(object) : 0;
    return good ? kStatusSuccess : kStatusObjectTypeMismatch;
}

void ObfReferenceObject(X86Context& ctx, uint32_t object) {
    Kernel& k = Kernel::of(ctx);
    if (known(k, object, "ObfReferenceObject")) k.objects.reference(object);
}
void ObfDereferenceObject(X86Context& ctx, uint32_t object) {
    Kernel& k = Kernel::of(ctx);
    if (known(k, object, "ObfDereferenceObject")) k.objects.dereference(object);
}

NtStatus NtClose(X86Context& ctx, uint32_t handle) { return Kernel::of(ctx).objects.close(handle); }

NtStatus NtDuplicateObject(X86Context& ctx, uint32_t source, Guest<uint32_t> target, uint32_t options) {
    Kernel& k = Kernel::of(ctx);
    uint32_t body = 0;
    const NtStatus status = k.objects.find(source, ObjectType::Any, body);
    *k.ptr(target) = status == kStatusSuccess ? k.objects.open(body) : 0;
    if (status == kStatusSuccess && options & kCloseSource) k.objects.close(source);    // after the new one: an only handle would take the object with it
    return status;
}
}  // namespace

void add_references(Exports& e) {
    NUE_XBOX_EXPORT(e, ObReferenceObjectByHandle);
    NUE_XBOX_EXPORT(e, ObReferenceObjectByPointer);
    NUE_XBOX_EXPORT(e, ObReferenceObjectByName);
    NUE_XBOX_EXPORT(e, ObOpenObjectByName);
    NUE_XBOX_EXPORT(e, ObOpenObjectByPointer);
    NUE_XBOX_EXPORT(e, ObfReferenceObject);
    NUE_XBOX_EXPORT(e, ObfDereferenceObject);
    NUE_XBOX_EXPORT(e, NtClose);
    NUE_XBOX_EXPORT(e, NtDuplicateObject);
}

}  // namespace nue::legacy::xbox::system::ob
