#define _CRT_SECURE_NO_WARNINGS
#include "winrt/property_value.hpp"
#include "crt/crt.hpp"
#include "winrt/platform.hpp"

#include <cmath>
#include <cstdio>
#include <iterator>

namespace nue::legacy::xone {
namespace {
struct IPropertyValue; struct IReference;
struct Kind { PropertyType type; const char *name, *signature; uint32_t size; };
constexpr Kind kKinds[] = {
    {PropertyType::UInt8, "UInt8", "u1", 1}, {PropertyType::Int16, "Int16", "i2", 2}, {PropertyType::UInt16, "UInt16", "u2", 2}, {PropertyType::Int32, "Int32", "i4", 4}, {PropertyType::UInt32, "UInt32", "u4", 4},
    {PropertyType::Int64, "Int64", "i8", 8}, {PropertyType::UInt64, "UInt64", "u8", 8}, {PropertyType::Single, "Single", "f4", 4}, {PropertyType::Double, "Double", "f8", 8}, {PropertyType::Char16, "Char16", "c2", 2},
    {PropertyType::Boolean, "Boolean", "b1", 1}, {PropertyType::String, "String", "string", 8}, {PropertyType::Guid, "Guid", "g16", 16},
    {PropertyType::DateTime, "Windows.Foundation.DateTime", "struct(Windows.Foundation.DateTime;i8)", 8}, {PropertyType::TimeSpan, "Windows.Foundation.TimeSpan", "struct(Windows.Foundation.TimeSpan;i8)", 8},
    {PropertyType::Point, "Windows.Foundation.Point", "struct(Windows.Foundation.Point;f4;f4)", 8}, {PropertyType::Size, "Windows.Foundation.Size", "struct(Windows.Foundation.Size;f4;f4)", 8},
    {PropertyType::Rect, "Windows.Foundation.Rect", "struct(Windows.Foundation.Rect;f4;f4;f4;f4)", 16},
};
const Kind* kind_of(PropertyType type) { for (const Kind& k : kKinds) if (k.type == type) return &k; return nullptr; }
constexpr HResult kMismatch = int32_t(0x80028CA0), kOverflow = int32_t(0x8002000A);

union Value { uint8_t u1; int16_t i2; uint16_t u2; int32_t i4; uint32_t u4; int64_t i8; uint64_t u8; float f4; double f8; char16_t c2; HString text; uint8_t raw[16]; };

class PropertyValue final : public RuntimeObject<PropertyValue, Interface<IPropertyValue>, Interface<IReference>> {
public:
    static constexpr const char* kName = "";
    static constexpr Guid kIids[] = {platform::kIidPropertyValue, kIidUnknown};      // the second one depends on the type: `iids`
    const Guid iids[2];
    const Guid listed[3] = {iids[0], kIidWeakReferenceSource, iids[1]};

    PropertyValue(const Kind& kind, const void* value) : iids{platform::kIidPropertyValue, generic_iid(std::string("pinterface({61c17706-2d65-11e0-9ae8-d48564015472};") + kind.signature + ")")}, kind_(kind) {
        using P = PropertyValue;
        std::memcpy(value_.raw, value, kind.size);
        if (kind.type == PropertyType::String) value_.text = share_string(value_.text);
        Interface<IPropertyValue>::vtable = vtable_named<Interface<IPropertyValue>, NUE_XONE_IINSPECTABLE(P), &P::get_Type, &P::get_IsNumericScalar, &P::Number<uint8_t>, &P::Number<int16_t>, &P::Number<uint16_t>, &P::Number<int32_t>,
            &P::Number<uint32_t>, &P::Number<int64_t>, &P::Number<uint64_t>, &P::Number<float>, &P::Number<double>, &P::Exact<PropertyType::Char16>, &P::Exact<PropertyType::Boolean>, &P::Text, &P::Identifier,
            &P::Exact<PropertyType::DateTime>, &P::Exact<PropertyType::TimeSpan>, &P::Exact<PropertyType::Point>, &P::Exact<PropertyType::Size>, &P::Exact<PropertyType::Rect>, &P::Array, &P::Array, &P::Array, &P::Array, &P::Array, &P::Array,
            &P::Array, &P::Array, &P::Array, &P::Array, &P::Array, &P::Array, &P::Array, &P::Array, &P::Array, &P::Array, &P::Array, &P::Array, &P::Array>("IPropertyValue");
        Interface<IReference>::vtable = vtable_named<Interface<IReference>, NUE_XONE_IINSPECTABLE(P), &P::get_Value>("IReference");
    }
    ~PropertyValue() { if (kind_.type == PropertyType::String) drop_string(value_.text); }
    void* query(const Guid& iid) {
        if (iid == iids[1]) return static_cast<Interface<IReference>*>(this);
        return iid == iids[0] ? static_cast<Interface<IPropertyValue>*>(this) : RuntimeObject::query(iid);
    }
    HResult GetIids(uint32_t* count, Guid** out) { return give_iids(listed, 3, count, out); }
    HResult GetRuntimeClassName(HString* out) { if (!out) return E_Pointer; *out = make_string("Windows.Foundation.IReference`1<" + std::string(kind_.name) + ">"); return S_Ok; }
    HResult get_Type(int32_t* out) { if (!out) return E_Pointer; *out = int32_t(kind_.type); return S_Ok; }
    HResult get_IsNumericScalar(bool* out) { if (!out) return E_Pointer; *out = false; return S_Ok; }      // what Windows answers, numbers included
    HResult get_Value(void* out) {
        if (!out) return E_Pointer;
        if (kind_.type == PropertyType::String) { const HString s = share_string(value_.text); std::memcpy(out, &s, 8); } else std::memcpy(out, value_.raw, kind_.size);
        return S_Ok;
    }
    template <PropertyType T> HResult Exact(void* out) { return !out ? E_Pointer : kind_.type == T ? get_Value(out) : kMismatch; }
    // A text and an identifier can each come out as the other.
    HResult Text(HString* out) { if (kind_.type != PropertyType::Guid) return Exact<PropertyType::String>(out); if (!out) return E_Pointer; const std::string t = text_of_value(PropertyType::Guid, value_.raw); *out = make_string(std::string_view(t).substr(1, 36)); return S_Ok; }
    HResult Identifier(Guid* out) {
        if (kind_.type != PropertyType::String) return Exact<PropertyType::Guid>(out);
        if (!out) return E_Pointer;
        std::string s = text_of(value_.text);
        if (s.size() == 36) s = "{" + s + "}";
        unsigned v[11];
        int end = 0;
        if (s.size() != 38 || std::sscanf(s.c_str(), "{%8x-%4x-%4x-%2x%2x-%2x%2x%2x%2x%2x%2x}%n", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &v[6], &v[7], &v[8], &v[9], &v[10], &end) != 11 || end != 38) return kMismatch;
        *out = {v[0], uint16_t(v[1]), uint16_t(v[2]), {uint8_t(v[3]), uint8_t(v[4]), uint8_t(v[5]), uint8_t(v[6]), uint8_t(v[7]), uint8_t(v[8]), uint8_t(v[9]), uint8_t(v[10])}};
        return S_Ok;
    }
    // A number comes out as any other numeric type that can hold it.
    template <class T> HResult Number(T* out) {
        if (!out) return E_Pointer;
        if (!numeric()) return kMismatch;
        switch (kind_.type) {
            case PropertyType::UInt8: return convert(value_.u1, out); case PropertyType::Int16: return convert(value_.i2, out); case PropertyType::UInt16: return convert(value_.u2, out);
            case PropertyType::Int32: return convert(value_.i4, out); case PropertyType::UInt32: return convert(value_.u4, out); case PropertyType::Int64: return convert(value_.i8, out);
            case PropertyType::UInt64: return convert(value_.u8, out); case PropertyType::Single: return convert(value_.f4, out); default: return convert(value_.f8, out);
        }
    }
    HResult Array(uint32_t* count, void** out) { if (!count || !out) return E_Pointer; *count = 0; *out = nullptr; return kMismatch; }
private:
    bool numeric() const { return kind_.type >= PropertyType::UInt8 && kind_.type <= PropertyType::Double; }
    // Only when nothing is lost: 3.5 is not an integer, and 2^64-1 not a float.
    template <class From, class To> static HResult convert(From from, To* out) {
        if constexpr (std::is_integral_v<From> && std::is_integral_v<To>) {
            if (!std::in_range<To>(from)) return kOverflow;
        } else if constexpr (std::is_floating_point_v<From> && std::is_floating_point_v<To>) {
            if (from == from && From(To(from)) != from) return kOverflow;
        } else {
            using Integer = std::conditional_t<std::is_integral_v<From>, From, To>;
            const double x = double(from), low = std::is_signed_v<Integer> ? -std::ldexp(1.0, int(sizeof(Integer)) * 8 - 1) : 0.0, high = std::ldexp(1.0, int(sizeof(Integer)) * 8 - (std::is_signed_v<Integer> ? 1 : 0));
            if constexpr (std::is_integral_v<To>) { if (!(x >= low && x < high) || std::trunc(x) != x) return kOverflow; }
            else { const double there = double(To(from)); if (there >= high || From(there) != from) return kOverflow; }
        }
        *out = To(from);
        return S_Ok;
    }
    const Kind& kind_;
    Value value_{};
};
template <class T> T read(const void* p) { T v; std::memcpy(&v, p, sizeof v); return v; }
std::string real(double v) {                                    // %G with 6 digits, as the runtime writes it: three digits in an exponent below 100
    char t[40];
    std::snprintf(t, sizeof t, "%G", v);
    std::string s(t);
    if (const size_t e = s.find('E'); e != std::string::npos && s.size() - e == 4) s.insert(e + 2, "0");
    return s;
}
}  // namespace

uint32_t size_of(PropertyType type) { const Kind* k = kind_of(type); return k ? k->size : 0; }
void* make_property_value(PropertyType type, const void* value) { const Kind* k = kind_of(type); return k ? make<PropertyValue>(*k, value)->guest() : nullptr; }
std::string text_of_value(PropertyType type, const void* v) {
    switch (type) {
        case PropertyType::UInt8: return std::to_string(read<uint8_t>(v)); case PropertyType::Int16: return std::to_string(read<int16_t>(v)); case PropertyType::UInt16: return std::to_string(read<uint16_t>(v));
        case PropertyType::Int32: return std::to_string(read<int32_t>(v)); case PropertyType::UInt32: return std::to_string(read<uint32_t>(v)); case PropertyType::Int64: return std::to_string(read<int64_t>(v));
        case PropertyType::UInt64: return std::to_string(read<uint64_t>(v)); case PropertyType::Single: return real(double(read<float>(v))); case PropertyType::Double: return real(read<double>(v));
        case PropertyType::Boolean: return read<uint8_t>(v) ? "true" : "false";
        case PropertyType::Guid: { std::string s = text_of(read<Guid>(v)); for (char& c : s) if (c >= 'A' && c <= 'F') c = char(c + 32); return s; }
        default: return {};
    }
}
}  // namespace nue::legacy::xone
