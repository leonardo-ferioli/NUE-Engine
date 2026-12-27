// Reads an executable's file for parse() and the parts of it. An address or an offset that leads outside gives a zero and clears `ok`, never a read outside the file.
#pragma once
#include "nue_legacy/xbox/loader/xbe.hpp"

#include <cstring>

namespace nue::legacy::xbox::loader {

struct Reader {
    std::span<const uint8_t> file;
    bool ok = true;
    bool has(uint64_t offset, uint64_t bytes) const { return offset <= file.size() && bytes <= file.size() - offset; }
    uint32_t u32(uint64_t offset) { uint32_t v = 0; if (has(offset, 4)) std::memcpy(&v, file.data() + offset, 4); else ok = false; return v; }
    uint16_t u16(uint64_t offset) { uint16_t v = 0; if (has(offset, 2)) std::memcpy(&v, file.data() + offset, 2); else ok = false; return v; }
    std::string text(uint64_t offset, size_t longest) const;        // up to a zero
    std::string utf16(uint64_t offset, unsigned units);             // the same, given back in UTF-8
};

inline bool fail(std::string* error, const std::string& text) { if (error) *error = "XBE: " + text; return false; }

// Where the bytes at a guest address are in the file, in the headers or in a section. kNowhere: they are not all in one of them.
inline constexpr uint64_t kNowhere = ~0ull;
uint64_t in_file(const Xbe& x, uint32_t address, uint32_t bytes);

// ---- parts of parse(), once the sections are known
bool read_tls(Reader& r, Xbe& x, std::string* error);
void read_extras(std::span<const uint8_t> file, Xbe& x);

// Whether all of what the TLS directory names is in memory when the title starts: its start code uses it before the title can load a section.
bool tls_at_start(const Xbe& x);

}  // namespace nue::legacy::xbox::loader
