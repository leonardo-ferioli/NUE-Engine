// The two halves of an unaligned access (lwl, lwr, swl, swr and the 64-bit forms), in both byte orders. Called by generated code and by the interpreter.
//
// An unaligned word lies in two aligned ones. The "left" instruction gets the address of its most significant byte and moves the bytes from there to the end of that aligned word in the direction of the least
// significant one; the "right" instruction gets the address of the least significant byte. Little-endian: lwl rt, 3(p) and lwr rt, 0(p). Big-endian: lwl rt, 0(p) and lwr rt, 3(p).
//
// The loads take the aligned word (`word`, a number as the guest's load of `at & ~3` gives it) and `at`, the address. The stores hand out the bytes they write as whole numbers of 1, 2, 4 or 8 bytes at aligned
// addresses, `store(address, uint8_t / uint16_t / uint32_t / uint64_t)`: nothing beside them is read or written, so they may go to a device.
#pragma once

#include "nue_legacy/mips/registers.hpp"

namespace nue::legacy::mips::ops::unaligned {

namespace detail {
// How far `at` is, in bits, from the end of its aligned unit of `bytes` where the most significant byte is (left) or the least significant one (right).
template <bool BigEndian> inline unsigned left_bits(uint32_t at, uint32_t bytes) { return 8 * (BigEndian ? at & (bytes - 1) : ~at & (bytes - 1)); }
template <bool BigEndian> inline unsigned right_bits(uint32_t at, uint32_t bytes) { return 8 * (BigEndian ? ~at & (bytes - 1) : at & (bytes - 1)); }

// Writes the low `count` bytes of `value`, a number of that size, at `at`, in the largest aligned pieces.
template <bool BigEndian, class Store> inline void put(uint64_t value, uint32_t at, uint32_t count, Store&& store) {
    while (count) {
        uint32_t size = 8;
        while (size > count || (at & (size - 1))) size >>= 1;
        const uint64_t piece = BigEndian ? value >> (8 * (count - size)) : value;
        switch (size) {
        case 8: store(at, uint64_t(piece)); break;
        case 4: store(at, uint32_t(piece)); break;
        case 2: store(at, uint16_t(piece)); break;
        default: store(at, uint8_t(piece)); break;
        }
        at += size;
        count -= size;
        if (!BigEndian && count) value >>= 8 * size;
    }
}
}  // namespace detail

// A 32-bit register gets the merged word; a 64-bit one its sign extension. When lwr does not reach the most significant byte, the upper half of a 64-bit register stays as it was: so the VR4300 (ares) and the
// R5900 (recorded in ps2autotests, cpu/ee/lsu).
template <bool BigEndian, class R> inline void lwl(R& r, uint32_t word, uint32_t at) {
    const unsigned s = detail::left_bits<BigEndian>(at, 4);
    set32(r, (lo32(r) & ((1u << s) - 1)) | word << s);
}
template <bool BigEndian, class R> inline void lwr(R& r, uint32_t word, uint32_t at) {
    const unsigned s = detail::right_bits<BigEndian>(at, 4);
    if (s == 0) { set32(r, word); return; }
    set64(r, (lo64(r) & 0xFFFFFFFF00000000ull) | (lo32(r) & ~(0xFFFFFFFFu >> s)) | word >> s);
}
template <bool BigEndian, class R> inline void ldl(R& r, uint64_t word, uint32_t at) {
    const unsigned s = detail::left_bits<BigEndian>(at, 8);
    set64(r, (lo64(r) & ((uint64_t(1) << s) - 1)) | word << s);
}
template <bool BigEndian, class R> inline void ldr(R& r, uint64_t word, uint32_t at) {
    const unsigned s = detail::right_bits<BigEndian>(at, 8);
    set64(r, s ? (lo64(r) & ~(~uint64_t(0) >> s)) | word >> s : word);
}

template <bool BigEndian, class Store> inline void swl(uint32_t value, uint32_t at, Store&& store) {
    const unsigned s = detail::left_bits<BigEndian>(at, 4);
    detail::put<BigEndian>(value >> s, BigEndian ? at : at & ~3u, 4 - s / 8, store);
}
template <bool BigEndian, class Store> inline void swr(uint32_t value, uint32_t at, Store&& store) {
    const unsigned s = detail::right_bits<BigEndian>(at, 4);
    detail::put<BigEndian>(value & (0xFFFFFFFFu >> s), BigEndian ? at & ~3u : at, 4 - s / 8, store);
}
template <bool BigEndian, class Store> inline void sdl(uint64_t value, uint32_t at, Store&& store) {
    const unsigned s = detail::left_bits<BigEndian>(at, 8);
    detail::put<BigEndian>(value >> s, BigEndian ? at : at & ~7u, 8 - s / 8, store);
}
template <bool BigEndian, class Store> inline void sdr(uint64_t value, uint32_t at, Store&& store) {
    const unsigned s = detail::right_bits<BigEndian>(at, 8);
    detail::put<BigEndian>(value & (~uint64_t(0) >> s), BigEndian ? at & ~7u : at, 8 - s / 8, store);
}

}  // namespace nue::legacy::mips::ops::unaligned
