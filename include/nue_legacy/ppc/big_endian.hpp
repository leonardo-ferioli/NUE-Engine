// Guest memory for host code: big-endian values, guest pointers, structures the game and the layer share.
//
//   struct OSMessage { be<uint32_t> message; be<uint32_t> args[3]; };       // the console's own layout, readable as it is
//   OSMessage* m = to_host<OSMessage>(base, address);
#pragma once
#include "nue_legacy/guest_memory.hpp"

#include <bit>
#include <concepts>
#include <cstdint>
#include <cstring>
#include <type_traits>

namespace nue::legacy::ppc {

namespace detail {
template <size_t N> struct Raw;
template <> struct Raw<1> { using type = uint8_t; static type swap(type v) { return v; } };
template <> struct Raw<2> { using type = uint16_t; static type swap(type v) { return __builtin_bswap16(v); } };
template <> struct Raw<4> { using type = uint32_t; static type swap(type v) { return __builtin_bswap32(v); } };
template <> struct Raw<8> { using type = uint64_t; static type swap(type v) { return __builtin_bswap64(v); } };
}  // namespace detail

template <class T> concept GuestScalar = std::is_arithmetic_v<T> || std::is_enum_v<T>;

template <GuestScalar T> inline T from_be(const void* p) {
    using R = detail::Raw<sizeof(T)>;
    typename R::type raw;
    std::memcpy(&raw, p, sizeof raw);
    return std::bit_cast<T>(R::swap(raw));
}
template <GuestScalar T> inline void to_be(void* p, T value) {
    using R = detail::Raw<sizeof(T)>;
    const typename R::type raw = R::swap(std::bit_cast<typename R::type>(value));
    std::memcpy(p, &raw, sizeof raw);
}

// A big-endian value where it lies in memory. Trivial, with the size and alignment of T, so a structure of these has the layout of the console's.
template <GuestScalar T> struct be {
    alignas(T) uint8_t bytes[sizeof(T)];
    operator T() const { return from_be<T>(bytes); }
    T get() const { return from_be<T>(bytes); }
    be& operator=(T v) { to_be<T>(bytes, v); return *this; }
    template <class U> be& operator+=(U v) { return *this = T(get() + v); }
    template <class U> be& operator-=(U v) { return *this = T(get() - v); }
    template <class U> be& operator|=(U v) { return *this = T(get() | v); }
    template <class U> be& operator&=(U v) { return *this = T(get() & v); }
};
static_assert(sizeof(be<uint32_t>) == 4 && std::is_trivial_v<be<double>>);

// A guest address that knows what it points to. 0 is null. In a structure: be<uint32_t> or BePtr<T>.
template <class T> struct GuestPtr {
    uint32_t address = 0;
    explicit operator bool() const { return address != 0; }
    T* host(uint8_t* base) const { return address ? reinterpret_cast<T*>(base + address) : nullptr; }
    bool operator==(const GuestPtr&) const = default;
};
template <class T> struct BePtr {
    be<uint32_t> address;
    explicit operator bool() const { return address.get() != 0; }
    T* host(uint8_t* base) const { return address.get() ? reinterpret_cast<T*>(base + address.get()) : nullptr; }
    BePtr& operator=(GuestPtr<T> p) { address = p.address; return *this; }
};

template <class T> inline T* to_host(uint8_t* base, uint32_t address) { return address ? reinterpret_cast<T*>(base + address) : nullptr; }
inline uint32_t to_guest(const uint8_t* base, const void* host) { return host ? uint32_t(static_cast<const uint8_t*>(host) - base) : 0; }

// Checked access through GuestMemory, for code that is handed addresses it does not trust. False when a byte is not mapped.
template <GuestScalar T> inline bool load_be(GuestMemory& memory, uint32_t address, T* out) {
    const uint8_t* p = memory.host(address, uint32_t(sizeof(T)));
    if (p) *out = from_be<T>(p);
    return p != nullptr;
}
template <GuestScalar T> inline bool store_be(GuestMemory& memory, uint32_t address, T value) {
    uint8_t* p = memory.host(address, uint32_t(sizeof(T)));
    if (p) to_be<T>(p, value);
    return p != nullptr;
}

}  // namespace nue::legacy::ppc
