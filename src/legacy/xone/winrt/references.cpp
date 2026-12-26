// Weak references, and the proxies of an object that belongs to another apartment. There is one apartment, so a proxy is the object.
#include "com/com_internal.hpp"
#include "winrt/platform.hpp"

#include <iterator>

namespace nue::legacy::xone::platform {
namespace {
constexpr Guid kIidNoMarshal{0xECC8691B, 0xC1DB, 0x4DC0, {0x85, 0x5E, 0x65, 0xF6, 0xC5, 0x51, 0xAF, 0x49}};
constexpr HResult kNotSupported = int32_t(0x80004021);          // CO_E_NOT_SUPPORTED

void* weak_reference(X64Context& c, void* object) {
    if (!object) raise(c, E_Pointer);
    void *source = nullptr, *weak = nullptr;
    check(c, query_interface(c, object, kIidWeakReferenceSource, &source));
    const GuestRef own = GuestRef::take(source);
    check(c, call_method<HResult>(c, source, 3, &weak));
    return weak;
}
void* resolve(X64Context& c, const Guid* iid, void** weak) {
    if (!weak || !*weak) return nullptr;
    void* object = nullptr;
    check(c, call_method<HResult>(c, *weak, 3, iid, &object));
    if (!object) release(c, std::exchange(*weak, nullptr));     // it will not come back
    return object;
}
void* context() { return com::object_context(); }
HResult proxy(X64Context& c, void* object, const Guid* iid, void*, void** out) {
    if (!object || !out) return E_Pointer;
    void* no_marshal = nullptr;
    if (query_interface(c, object, kIidNoMarshal, &no_marshal) >= 0) { release(c, no_marshal); *out = nullptr; return kNotSupported; }
    return query_interface(c, object, *iid, out);
}
HResult release_in_context(X64Context& c, void* object, void*) { release(c, object); return S_Ok; }
const Export kExports[] = {
    NUE_VCC("?GetWeakReference@Details@Platform@@YAPEAU__abi_IUnknown@@QE$ADVObject@2@@Z", weak_reference), NUE_VCC("?ResolveWeakReference@Details@Platform@@YAPE$AAVObject@2@AEBU_GUID@@PEAPEAU__abi_IUnknown@@@Z", resolve),
    NUE_VCC("?GetObjectContext@Details@Platform@@YAPEAUIUnknown@@XZ", context), NUE_VCC_AS("?GetProxyImpl@Details@Platform@@YAJPEAUIUnknown@@AEBU_GUID@@0PEAPEAU3@@Z", proxy, Done, "the object itself: there is one apartment"),
    NUE_VCC("?ReleaseInContextImpl@Details@Platform@@YAJPEAUIUnknown@@0@Z", release_in_context),
};
}  // namespace
void add_references() { add_library("vccorlib110.dll", kExports, std::size(kExports)); }
}  // namespace nue::legacy::xone::platform
