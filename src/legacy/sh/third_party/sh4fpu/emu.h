// Not from MAME. sh4fpu.cpp begins with `#include "emu.h"`, the header that every file of MAME starts from; this small one takes its place, so that the file itself stays as it was. It has the names that the file uses
// of it, written for NUE: the integer types, a field of bits, a number with fewer bits extended by its sign, a mask.
// These names are global: only sh4fpu.cpp and src/legacy/sh/runtime/vector.cpp include this.
#pragma once

#include <cstdint>
#include <type_traits>

using u8 = std::uint8_t;
using u16 = std::uint16_t;
using u32 = std::uint32_t;
using u64 = std::uint64_t;
using s32 = std::int32_t;
using s64 = std::int64_t;

namespace util {
template <class T> constexpr T make_bitmask(unsigned bits) { return bits < sizeof(T) * 8 ? T((T(1) << bits) - 1) : T(~T(0)); }
template <class T> constexpr std::make_signed_t<T> sext(T value, unsigned bits) {
    static_assert(std::is_unsigned_v<T>);
    const unsigned spare = unsigned(sizeof(T) * 8) - bits;
    return std::make_signed_t<T>(T(value << spare)) >> spare;
}
}  // namespace util

template <class T> constexpr T BIT(T value, unsigned at) { return (value >> at) & T(1); }
template <class T> constexpr T BIT(T value, unsigned at, unsigned bits) { return (value >> at) & util::make_bitmask<T>(bits); }
