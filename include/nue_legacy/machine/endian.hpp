// Values in guest memory: be<T> and le<T> are fields of the structures a guest and the host share, and load_guest / store_guest read a scalar of either byte order. Hosts are little-endian.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <type_traits>

namespace nue::legacy::machine {

namespace detail {
template <size_t N> struct Raw;
template <> struct Raw<1> { using type = uint8_t; static constexpr type swap(type v) { return v; } };
template <> struct Raw<2> { using type = uint16_t; static constexpr type swap(type v) { return type(v << 8 | v >> 8); } };
template <> struct Raw<4> { using type = uint32_t; static constexpr type swap(type v) { return v << 24 | (v & 0xFF00u) << 8 | (v >> 8 & 0xFF00u) | v >> 24; } };
template <> struct Raw<8> {
    using type = uint64_t;
    static constexpr type swap(type v) { return type(Raw<4>::swap(uint32_t(v))) << 32 | Raw<4>::swap(uint32_t(v >> 32)); }
};
}  // namespace detail

// The scalar at `p` (any alignment), kept there in the given byte order.
template <class T, bool BigEndian> inline T load_guest(const void* p) {
    static_assert(std::is_arithmetic_v<T> || std::is_enum_v<T>, "scalars only");
    using R = detail::Raw<sizeof(T)>;
    typename R::type raw;
    std::memcpy(&raw, p, sizeof raw);
    if constexpr (BigEndian) raw = R::swap(raw);
    T v;
    std::memcpy(&v, &raw, sizeof v);
    return v;
}
template <class T, bool BigEndian> inline void store_guest(void* p, T v) {
    static_assert(std::is_arithmetic_v<T> || std::is_enum_v<T>, "scalars only");
    using R = detail::Raw<sizeof(T)>;
    typename R::type raw;
    std::memcpy(&raw, &v, sizeof raw);
    if constexpr (BigEndian) raw = R::swap(raw);
    std::memcpy(p, &raw, sizeof raw);
}
template <class T> inline T load_be(const void* p) { return load_guest<T, true>(p); }
template <class T> inline T load_le(const void* p) { return load_guest<T, false>(p); }
template <class T> inline void store_be(void* p, T v) { store_guest<T, true>(p, v); }
template <class T> inline void store_le(void* p, T v) { store_guest<T, false>(p, v); }

// A field of a guest structure: the size and alignment of T, converted when it is read or written. A structure made of these can be laid over guest memory.
template <class T, bool BigEndian> struct GuestValue {
    alignas(sizeof(T)) unsigned char bytes[sizeof(T)];
    operator T() const { return load_guest<T, BigEndian>(bytes); }
    T get() const { return load_guest<T, BigEndian>(bytes); }
    GuestValue& operator=(T v) { store_guest<T, BigEndian>(bytes, v); return *this; }
};
template <class T> using be = GuestValue<T, true>;
template <class T> using le = GuestValue<T, false>;

}  // namespace nue::legacy::machine
