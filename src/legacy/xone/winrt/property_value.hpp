// Windows.Foundation.PropertyValue: a number, a text or a small structure as an object. C++/CX makes them when a value becomes a Platform::Object^.
#pragma once
#include "nue_legacy/xone/winrt.hpp"

namespace nue::legacy::xone {
enum class PropertyType : int32_t {
    Empty = 0, UInt8 = 1, Int16 = 2, UInt16 = 3, Int32 = 4, UInt32 = 5, Int64 = 6, UInt64 = 7, Single = 8, Double = 9, Char16 = 10, Boolean = 11, String = 12, Inspectable = 13, DateTime = 14, TimeSpan = 15, Guid = 16,
    Point = 17, Size = 18, Rect = 19, OtherType = 20, OtherTypeArray = 1044
};
uint32_t size_of(PropertyType type);                            // 0: not a scalar
// `value` points to it; a text is an HSTRING, of which the object takes one more reference. One reference to IPropertyValue's own identity, or null.
void* make_property_value(PropertyType type, const void* value);
std::string text_of_value(PropertyType type, const void* value);        // as Object::ToString writes it; empty for the ones it does not write
}  // namespace nue::legacy::xone
