// nue::legacy::x360 - puts a recompiled Xbox 360 image into NUE's guest arena.
//
// The code nue_x360_recomp writes reads memory as `base + guest_address` and finds the target of an indirect call in a table that lives in guest
// memory. ArenaMemory::base() is that `base`; load() commits the image and fills the table. The guest is big-endian: use load_be / store_be from host
// code (GuestMemory::read_u32 / write_u32 are native-endian, made for x86 guests).
#pragma once

#include "nue_legacy/guest_memory.hpp"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <type_traits>

namespace nue::legacy::x360 {

// Arena settings for this guest. The default allocator range of ArenaConfig covers the addresses of the console's image (0x82000000) and physical
// memory (0xA0000000 and up), so the allocator is kept in the 64 KiB page virtual range, 0x40000000 - 0x7F000000.
inline ArenaConfig arena_config() {
    ArenaConfig c;
    c.alloc_begin = 0x40000000u;
    c.alloc_end = 0x7F000000u;
    return c;
}

// The PPC_* values of the generated ppc_config.h / ppc_context.h (see NUE_X360_IMAGE_LAYOUT).
struct ImageLayout {
    uint64_t image_base = 0, image_size = 0;
    uint64_t code_base = 0, code_size = 0;
    uint64_t function_table = 0;
};
#define NUE_X360_IMAGE_LAYOUT() \
    ::nue::legacy::x360::ImageLayout { PPC_IMAGE_BASE, PPC_IMAGE_SIZE, PPC_CODE_BASE, PPC_CODE_SIZE, PPC_FUNC_TABLE_BASE }

// Commits and copies the image, then fills the indirect-call table from the generated PPCFuncMappings (ends at a null host pointer). A slot with no
// function stays null: build the game with PPC_CHECK_INDIRECT_CALLS to report a call through one.
template <class Mapping>
nue_result load(ArenaMemory& memory, const ImageLayout& layout, const void* image, size_t image_bytes, const Mapping* functions) {
    static_assert(sizeof(void*) == 8, "the generated code needs a 64-bit host");
    constexpr uint64_t kSpace = 4ull << 30;
    const uint64_t table_bytes = layout.code_size * 2;   // one 8-byte host pointer per 4-byte instruction
    if (!image || !functions || image_bytes == 0 || image_bytes > layout.image_size || layout.code_size == 0) return NUE_ERR_INVALID_ARGUMENT;
    if (layout.image_base + layout.image_size > kSpace || layout.function_table + table_bytes > kSpace) return NUE_ERR_INVALID_ARGUMENT;
    if (layout.function_table < layout.image_base + layout.image_size && layout.image_base < layout.function_table + table_bytes) return NUE_ERR_INVALID_ARGUMENT;

    nue_result r = memory.commit(uint32_t(layout.image_base), uint32_t(layout.image_size), kPageReadWrite);
    if (NUE_FAILED(r)) return r;
    r = memory.commit(uint32_t(layout.function_table), uint32_t(table_bytes), kPageReadWrite);
    if (NUE_FAILED(r)) return r;

    std::memcpy(memory.base() + layout.image_base, image, image_bytes);
    for (const Mapping* f = functions; f->host; ++f) {
        const uint64_t offset = uint64_t(f->guest) - layout.code_base;
        if (f->guest < layout.code_base || offset >= layout.code_size) continue;   // an import thunk outside the code sections
        std::memcpy(memory.base() + layout.function_table + offset * 2, &f->host, sizeof(f->host));
    }
    return NUE_OK;
}

namespace detail {
template <size_t N> struct Bits;
template <> struct Bits<1> { using type = uint8_t; static type swap(type v) { return v; } };
template <> struct Bits<2> { using type = uint16_t; static type swap(type v) { return __builtin_bswap16(v); } };
template <> struct Bits<4> { using type = uint32_t; static type swap(type v) { return __builtin_bswap32(v); } };
template <> struct Bits<8> { using type = uint64_t; static type swap(type v) { return __builtin_bswap64(v); } };
}  // namespace detail

// Big-endian access from host code. False when the address is not mapped.
template <class T>
bool load_be(GuestMemory& memory, uint32_t address, T* out) {
    static_assert(std::is_arithmetic<T>::value || std::is_enum<T>::value, "scalars only");
    using B = detail::Bits<sizeof(T)>;
    const uint8_t* p = memory.host(address, uint32_t(sizeof(T)));
    if (!p) return false;
    typename B::type raw;
    std::memcpy(&raw, p, sizeof raw);
    raw = B::swap(raw);
    std::memcpy(out, &raw, sizeof raw);
    return true;
}

template <class T>
bool store_be(GuestMemory& memory, uint32_t address, T value) {
    static_assert(std::is_arithmetic<T>::value || std::is_enum<T>::value, "scalars only");
    using B = detail::Bits<sizeof(T)>;
    uint8_t* p = memory.host(address, uint32_t(sizeof(T)));
    if (!p) return false;
    typename B::type raw;
    std::memcpy(&raw, &value, sizeof raw);
    raw = B::swap(raw);
    std::memcpy(p, &raw, sizeof raw);
    return true;
}

}  // namespace nue::legacy::x360
