// ToString of the value types: the functions receive the address of the value.
#include "winrt/platform.hpp"
#include "winrt/property_value.hpp"

#include <iterator>

namespace nue::legacy::xone::platform {
namespace {
template <PropertyType T> HString to_string(const void* value) { return make_string(text_of_value(T, value)); }
HString enum_to_string(X64Context& c, void* boxed) {            // the name of its type, which its class gives
    HString name = nullptr;
    void* found = nullptr;
    if (query_interface(c, boxed, kIidInspectable, &found) < 0) return nullptr;
    const GuestRef own = GuestRef::take(found);
    call_method<HResult>(c, found, 4, &name);
    return name;
}
const Export kExports[] = {
    NUE_VCC("?ToString@Boolean@Platform@@QEAAPE$AAVString@2@XZ", to_string<PropertyType::Boolean>), NUE_VCC("?ToString@int32@default@@QEAAPE$AAVString@Platform@@XZ", to_string<PropertyType::Int32>),
    NUE_VCC("?ToString@uint16@default@@QEAAPE$AAVString@Platform@@XZ", to_string<PropertyType::UInt16>), NUE_VCC("?ToString@uint32@default@@QEAAPE$AAVString@Platform@@XZ", to_string<PropertyType::UInt32>),
    NUE_VCC("?ToString@uint64@default@@QEAAPE$AAVString@Platform@@XZ", to_string<PropertyType::UInt64>), NUE_VCC("?ToString@int64@default@@QEAAPE$AAVString@Platform@@XZ", to_string<PropertyType::Int64>),
    NUE_VCC("?ToString@uint8@default@@QEAAPE$AAVString@Platform@@XZ", to_string<PropertyType::UInt8>), NUE_VCC("?ToString@int16@default@@QEAAPE$AAVString@Platform@@XZ", to_string<PropertyType::Int16>),
    NUE_VCC("?ToString@float32@default@@QEAAPE$AAVString@Platform@@XZ", to_string<PropertyType::Single>), NUE_VCC("?ToString@float64@default@@QEAAPE$AAVString@Platform@@XZ", to_string<PropertyType::Double>),
    NUE_VCC("?ToString@Guid@Platform@@QEAAPE$AAVString@2@XZ", to_string<PropertyType::Guid>), NUE_VCC_AS("?ToString@Enum@Platform@@QE$AAAPE$AAVString@2@XZ", enum_to_string, Done, "the name of the type"),
};
}  // namespace
void add_numbers() { add_library("vccorlib110.dll", kExports, std::size(kExports)); }
}  // namespace nue::legacy::xone::platform
