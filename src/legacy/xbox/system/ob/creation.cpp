// Objects that a driver of the title makes, of the kernel's types or of one of its own.
#include "ob/ob.hpp"

namespace nue::legacy::xbox::system::ob {
namespace {
NtStatus ObCreateObject(X86Context& ctx, uint32_t type, Guest<ObjectAttributes> attributes, uint32_t bytes, Guest<uint32_t> object) {
    Kernel& k = Kernel::of(ctx);
    if (attributes && k.ptr(attributes)->ObjectName) {              // only looked at here. ObInsertObject gives it
        const std::string_view name = k.text(k.ptr(attributes)->ObjectName);
        if (name.empty() || name == "\\" || name.find("\\\\") != std::string_view::npos) return kStatusObjectNameInvalid;
    }
    const ObjectType t = k.objects.type_at(type);
    if (t == ObjectType::Any) return kStatusInvalidParameter;
    const uint32_t body = k.objects.create(t, bytes);
    if (!body) return kStatusInsufficientResources;
    *k.ptr(object) = body;
    return kStatusSuccess;
}
NtStatus ObInsertObject(X86Context& ctx, uint32_t object, Guest<ObjectAttributes> attributes, uint32_t references, Guest<uint32_t> handle) {
    Kernel& k = Kernel::of(ctx);
    return k.objects.insert(object, k.ptr(attributes), *k.ptr(handle), references);
}
void ObMakeTemporaryObject(X86Context& ctx, uint32_t object) { Kernel::of(ctx).objects.make_temporary(object); }
}  // namespace

void add_creation(Exports& e) {
    NUE_XBOX_EXPORT(e, ObCreateObject);
    NUE_XBOX_EXPORT(e, ObInsertObject);
    NUE_XBOX_EXPORT(e, ObMakeTemporaryObject);
}

}  // namespace nue::legacy::xbox::system::ob
