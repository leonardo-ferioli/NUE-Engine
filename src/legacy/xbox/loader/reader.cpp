#include "reader.hpp"

#include "code_page.hpp"

namespace nue::legacy::xbox::loader {

std::string Reader::text(uint64_t offset, size_t longest) const {
    std::string s;
    for (; s.size() < longest && has(offset + s.size(), 1) && file[offset + s.size()]; ) s += char(file[offset + s.size()]);
    return s;
}

std::string Reader::utf16(uint64_t offset, unsigned units) {
    std::string s;
    for (unsigned n = 0; n < units; ++n) {
        uint32_t c = u16(offset + 2 * n);
        if (c == 0) break;
        if (c >= 0xD800 && c < 0xDC00 && n + 1 < units) {
            const uint32_t low = u16(offset + 2 * n + 2);
            if (low >= 0xDC00 && low < 0xE000) { c = 0x10000 + ((c - 0xD800) << 10) + (low - 0xDC00); ++n; }
        }
        append_utf8(s, c);
    }
    return s;
}

uint64_t in_file(const Xbe& x, uint32_t address, uint32_t bytes) {
    const auto holds = [&](uint32_t begin, uint32_t size) { return address - begin < size && bytes <= size - (address - begin); };     // an address below `begin` wraps, and is too large
    if (holds(x.base, x.headers_size)) return address - x.base;
    for (const XbeSection& s : x.sections) if (holds(s.address, s.file_size)) return uint64_t(s.file_offset) + (address - s.address);
    return kNowhere;
}

}  // namespace nue::legacy::xbox::loader
