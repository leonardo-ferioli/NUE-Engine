// IPropertyValue of the program's own boxes (Platform::Box, the IBox of a structure or an enumeration): the program has the object and asks for the table of
// functions of that interface, which is 8 bytes after the object's start.
#include "winrt/platform.hpp"
#include "winrt/property_value.hpp"

#include <iterator>

namespace nue::legacy::xone::platform {
namespace {
void* owner(void* self) { return static_cast<uint8_t*>(self) - 8; }
HResult query(X64Context& c, void* self, const Guid* iid, void** out) { return call_method<HResult>(c, owner(self), 0, iid, out); }
uint32_t more(X64Context& c, void* self) { return call_method<uint32_t>(c, owner(self), 1); }
uint32_t fewer(X64Context& c, void* self) { return call_method<uint32_t>(c, owner(self), 2); }
HResult iids(X64Context& c, void* self, uint32_t* count, Guid** out) { return call_method<HResult>(c, owner(self), 3, count, out); }
HResult name(X64Context& c, void* self, HString* out) { return call_method<HResult>(c, owner(self), 4, out); }
HResult trust(X64Context& c, void* self, int32_t* out) { return call_method<HResult>(c, owner(self), 5, out); }
template <PropertyType T> HResult type(void*, int32_t* out) { if (!out) return E_Pointer; *out = int32_t(T); return S_Ok; }
HResult numeric(void*, bool* out) { if (!out) return E_Pointer; *out = false; return S_Ok; }
HResult no_value(void*, void*) { return E_NotImpl; }
HResult no_array(void*, uint32_t*, void** out) { if (out) *out = nullptr; return E_NotImpl; }

template <PropertyType T> const uint64_t* table() {
    static const uint64_t* made = [] {
        static uint64_t t[45] = {host<&query>("IBox::QueryInterface"), host<&more>("IBox::AddRef"), host<&fewer>("IBox::Release"), host<&iids>("IBox::GetIids"), host<&name>("IBox::GetRuntimeClassName"), host<&trust>("IBox::GetTrustLevel"),
            host<&type<T>>("IBox::get_Type"), host<&numeric>("IBox::get_IsNumericScalar")};
        for (unsigned i = 8; i < 45; ++i) t[i] = i < 26 ? host<&no_value>("IBox: a value of another type") : host<&no_array>("IBox: an array of another type");
        return t;
    }();
    return made;
}
const void* box_table(void*) { return table<PropertyType::OtherType>(); }
const void* box_array_table(void*) { return table<PropertyType::OtherTypeArray>(); }
const Export kExports[] = {
    NUE_VCC("?GetIBoxVtable@Details@Platform@@YAPEAXPEAX@Z", box_table), NUE_VCC_AS("?GetIBoxArrayVtable@Details@Platform@@YAPEAXPEAX@Z", box_array_table, Done, "its arrays are not given through IPropertyValue"),
};
}  // namespace
void add_values() { add_library("vccorlib110.dll", kExports, std::size(kExports)); }
}  // namespace nue::legacy::xone::platform
