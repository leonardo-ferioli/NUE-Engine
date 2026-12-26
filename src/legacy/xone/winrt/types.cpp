// Platform::Object, Type and what C++/CX does with a value that becomes an object.
#include "kernel/kernel.hpp"
#include "winrt/platform.hpp"
#include "winrt/property_value.hpp"

#include <iterator>

namespace nue::legacy::xone::platform {
namespace {
struct TypeDescriptor { const char16_t* name; int32_t id; };    // __abi_type_descriptor, a constant of the program

class Type final : public Interface<IObject>, public Interface<IPrintable>, public Interface<IEquatable>, public Interface<IClosable> {
public:
    explicit Type(const TypeDescriptor* d) : descriptor(d) {
        using T = Type;
        Interface<IObject>::vtable = vtable_named<Interface<IObject>, NUE_XONE_IINSPECTABLE(T)>("Platform::Type");
        Interface<IPrintable>::vtable = vtable_named<Interface<IPrintable>, NUE_XONE_IINSPECTABLE(T), &T::ToStringRuntime, &T::Name>("Platform::Type (IPrintable)");
        Interface<IEquatable>::vtable = vtable_named<Interface<IEquatable>, NUE_XONE_IINSPECTABLE(T), &T::EqualsRuntime, &T::HashRuntime, &T::Equals, &T::Hash>("Platform::Type (IEquatable)");
        Interface<IClosable>::vtable = vtable_named<Interface<IClosable>, NUE_XONE_IINSPECTABLE(T), &T::CloseRuntime, &T::Close>("Platform::Type (IDisposable)");
    }
    const TypeDescriptor* descriptor;

    HResult QueryInterface(const Guid* iid, void** out) {
        if (!out) return E_Pointer;
        *out = *iid == kIidUnknown || *iid == kIidInspectable || *iid == kIidAgileObject ? static_cast<Interface<IObject>*>(this) : *iid == kIidPrintable ? static_cast<void*>(static_cast<Interface<IPrintable>*>(this))
            : *iid == kIidEquatable ? static_cast<void*>(static_cast<Interface<IEquatable>*>(this)) : *iid == kIidClosable ? static_cast<void*>(static_cast<Interface<IClosable>*>(this)) : nullptr;
        if (!*out) return E_NoInterface;
        AddRef();
        return S_Ok;
    }
    uint32_t AddRef() { return references_.fetch_add(1, std::memory_order_relaxed) + 1; }
    uint32_t Release() { const uint32_t left = references_.fetch_sub(1, std::memory_order_acq_rel) - 1; if (!left) delete this; return left; }
    HResult GetIids(uint32_t* count, Guid** out) { static constexpr Guid kIids[] = {kIidClosable, kIidEquatable, kIidPrintable}; return give_iids(kIids, 3, count, out); }
    HResult GetRuntimeClassName(HString* out) { if (!out) return E_Pointer; *out = make_string("Platform.Type"); return S_Ok; }
    HResult GetTrustLevel(int32_t* out) { if (!out) return E_Pointer; *out = 0; return S_Ok; }
    HResult ToStringRuntime(HString* out) { if (!out) return E_Pointer; *out = Name(); return S_Ok; }
    HString Name() { return make_string(std::u16string_view(descriptor->name)); }
    HResult EqualsRuntime(void* other, bool* out) { if (!out) return E_Pointer; *out = Equals(other); return S_Ok; }
    HResult HashRuntime(int32_t* out) { if (!out) return E_Pointer; *out = Hash(); return S_Ok; }
    bool Equals(void* other) {
        if (!other || *static_cast<const uint64_t* const*>(other) != Interface<IObject>::vtable) return false;
        return static_cast<Type*>(static_cast<Interface<IObject>*>(other))->descriptor == descriptor;
    }
    int32_t Hash() { return int32_t(uint32_t(reinterpret_cast<uint64_t>(descriptor) >> 3)); }
    HResult CloseRuntime() { return S_Ok; }
    void Close() {}
private:
    std::atomic<uint32_t> references_{1};
};
void* make_type_id(const TypeDescriptor* d) { return static_cast<Interface<IObject>*>(new Type(d)); }
HString full_name(void* type) { return static_cast<Type*>(static_cast<Interface<IObject>*>(type))->Name(); }

void* nothing(void* self) { return self; }                      // the constructors of Object and Delegate

bool object_equals(X64Context& c, void* self, void* other) { return equal(c, self, other); }

// The numbers the compiler gives to the types it knows (__abi_type_descriptor::id).
PropertyType property_type(int32_t id) {
    switch (id) {
        case 3: return PropertyType::Boolean; case 4: return PropertyType::Char16; case 6: return PropertyType::UInt8; case 7: return PropertyType::Int16; case 8: return PropertyType::UInt16; case 9: return PropertyType::Int32;
        case 10: return PropertyType::UInt32; case 11: return PropertyType::Int64; case 12: return PropertyType::UInt64; case 13: return PropertyType::Single; case 14: return PropertyType::Double; case 16: return PropertyType::DateTime;
        case 19: return PropertyType::TimeSpan; case 20: return PropertyType::Point; case 21: return PropertyType::Size; case 22: return PropertyType::Rect; case 23: return PropertyType::Guid; default: return PropertyType::Empty;
    }
}
void* create_value(void* type, const void* value) { return make_property_value(property_type(static_cast<Type*>(static_cast<Interface<IObject>*>(type))->descriptor->id), value); }

HString class_name(X64Context& c, void* object) {
    void* found = nullptr;
    HString name = nullptr;
    if (query_interface(c, object, kIidInspectable, &found) < 0) return nullptr;
    const GuestRef inspectable = GuestRef::take(found);
    call_method<HResult>(c, found, 4, &name);
    return name;
}
HString value_text(X64Context& c, void* value) {                // IPropertyValue; null when it is not one that has a text
    static constexpr struct { PropertyType type; unsigned slot; } kGetters[] = {
        {PropertyType::UInt8, 8}, {PropertyType::Int16, 9}, {PropertyType::UInt16, 10}, {PropertyType::Int32, 11}, {PropertyType::UInt32, 12}, {PropertyType::Int64, 13}, {PropertyType::UInt64, 14}, {PropertyType::Single, 15},
        {PropertyType::Double, 16}, {PropertyType::Char16, 17}, {PropertyType::Boolean, 18}, {PropertyType::String, 19}, {PropertyType::Guid, 20},
    };
    int32_t type = 0;
    if (call_method<HResult>(c, value, 6, &type) < 0) return nullptr;
    for (const auto& g : kGetters) if (int32_t(g.type) == type) {
        alignas(16) uint8_t raw[16] = {};
        if (call_method<HResult>(c, value, g.slot, static_cast<uint8_t*>(raw)) < 0) return nullptr;
        if (g.type == PropertyType::String) { HString s; std::memcpy(&s, raw, 8); return s; }
        if (g.type == PropertyType::Char16) { char16_t ch; std::memcpy(&ch, raw, 2); return make_string(std::u16string_view(&ch, 1)); }
        return make_string(text_of_value(g.type, raw));
    }
    return nullptr;
}
HString object_to_string(X64Context& c, void* object, bool printable) {
    if (!object) return nullptr;
    void* found = nullptr;
    if (printable && query_interface(c, object, kIidPrintable, &found) >= 0) {
        const GuestRef own = GuestRef::take(found);
        HString s = nullptr;
        check(c, call_method<HResult>(c, found, 6, &s));
        return s;
    }
    if (query_interface(c, object, kIidPropertyValue, &found) >= 0) {
        const GuestRef value = GuestRef::take(found);
        if (const HString s = value_text(c, found)) return s;
    }
    return class_name(c, object);
}

const Export kExports[] = {
    NUE_VCC("??0Object@Platform@@QE$AAA@XZ", nothing), NUE_VCC("??0Delegate@Platform@@QE$AAA@XZ", nothing), NUE_VCC("?Equals@Object@Platform@@QE$AAA_NPE$AAV12@@Z", object_equals),
    NUE_VCC("?__abi_make_type_id@@YAPE$AAVType@Platform@@AEBU__abi_type_descriptor@@@Z", make_type_id), NUE_VCC("?get@FullName@Type@Platform@@QE$AAAPE$AAVString@3@XZ", full_name),
    NUE_VCC("?CreateValue@Details@Platform@@YAPE$AAVObject@2@PE$AAVType@2@PEBX@Z", create_value), NUE_VCC("?__abi_ObjectToString@__abi_details@@YAPE$AAVString@Platform@@PE$AAVObject@3@_N@Z", object_to_string),
};
}  // namespace

bool equal(X64Context& c, void* a, void* b) {
    if (a == b) return true;
    if (!a || !b) return false;
    void *x = nullptr, *y = nullptr;
    if (query_interface(c, a, kIidEquatable, &x) >= 0) {
        const GuestRef own = GuestRef::take(x);
        bool same = false;
        check(c, call_method<HResult>(c, x, 6, b, &same));
        return same;
    }
    if (query_interface(c, a, kIidPropertyValue, &x) >= 0) {
        const GuestRef first = GuestRef::take(x);
        if (query_interface(c, b, kIidPropertyValue, &y) >= 0) {
            const GuestRef second = GuestRef::take(y);
            int32_t s = 0, t = 0;
            call_method<HResult>(c, x, 6, &s);
            call_method<HResult>(c, y, 6, &t);
            const uint32_t size = size_of(PropertyType(s));
            if (s != t) return false;
            if (size) {
                alignas(16) uint8_t v[16] = {}, w[16] = {};
                const unsigned slot = s <= 9 ? unsigned(s) + 7 : s <= 12 ? unsigned(s) + 7 : s == 16 ? 20 : s < 16 ? unsigned(s) + 7 : unsigned(s) + 6;
                call_method<HResult>(c, x, slot, static_cast<uint8_t*>(v));
                call_method<HResult>(c, y, slot, static_cast<uint8_t*>(w));
                if (PropertyType(s) != PropertyType::String) return !std::memcmp(v, w, size);
                HString one, two;
                std::memcpy(&one, v, 8); std::memcpy(&two, w, 8);
                const bool same = view(one) == view(two);
                drop_string(one); drop_string(two);
                return same;
            }
        }
    }
    if (query_interface(c, a, kIidUnknown, &x) < 0) return false;
    const GuestRef first = GuestRef::take(x);
    if (query_interface(c, b, kIidUnknown, &y) < 0) return false;
    const GuestRef second = GuestRef::take(y);
    return x == y;
}
void* make_type(const char16_t* name) { return make_type_id(new TypeDescriptor{name, 0}); }
void add_types() { add_library("vccorlib110.dll", kExports, std::size(kExports)); }
}  // namespace nue::legacy::xone::platform
