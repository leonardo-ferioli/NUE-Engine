// What the readers of this module share: a file's bytes, every offset checked, and how they say what is wrong with it.
#pragma once
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <span>
#include <string>

namespace nue::legacy::ps4::loader {

using ull = unsigned long long;                        // for printf
inline constexpr uint64_t kNowhere = ~0ull;

struct Bytes {
    std::span<const uint8_t> data;
    bool has(uint64_t offset, uint64_t bytes) const { return offset <= data.size() && bytes <= data.size() - offset; }
    template <class T> bool read(uint64_t offset, T& out) const {
        if (!has(offset, sizeof(T))) return false;
        std::memcpy(&out, data.data() + offset, sizeof(T));
        return true;
    }
    Bytes part(uint64_t offset, uint64_t bytes) const { return {data.subspan(static_cast<size_t>(offset), static_cast<size_t>(bytes))}; }       // after has()
};

// "eboot.bin: <what>", and false.
#if defined(__clang__) || defined(__GNUC__)
__attribute__((format(printf, 3, 4)))
#endif
inline bool fail(std::string& error, const std::string& file, const char* format, ...) {
    char text[512];
    va_list arguments;
    va_start(arguments, format);
    std::vsnprintf(text, sizeof text, format, arguments);
    va_end(arguments);
    error = file + ": " + text;
    return false;
}

}  // namespace nue::legacy::ps4::loader
