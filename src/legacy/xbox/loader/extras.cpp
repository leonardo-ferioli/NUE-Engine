// What nothing runs by: a damaged address here leaves the field empty, because the console would run the title all the same.
#include "reader.hpp"

namespace nue::legacy::xbox::loader {
namespace {
constexpr uint32_t kWithFeatures = 0x180;                           // size of the image's header from which on it has the two words for them
constexpr uint32_t kMostFeatures = 256;
constexpr size_t kLongestPath = 1024;
}  // namespace

void read_extras(std::span<const uint8_t> file, Xbe& x) {
    Reader r{file};
    if (r.u32(0x110) >= kWithFeatures && x.headers_size >= kWithFeatures) {
        const uint32_t count = r.u32(0x17C);
        const uint64_t at = count && count <= kMostFeatures ? in_file(x, r.u32(0x178), count * 16) : kNowhere;
        for (uint64_t n = 0; at != kNowhere && n < count; ++n) {
            const uint64_t f = at + n * 16;
            x.features.push_back({r.text(f, 8), r.u16(f + 8), r.u16(f + 10), r.u16(f + 12), r.u16(f + 14)});
        }
    }
    const uint64_t path = in_file(x, r.u32(0x14C), 1), name = in_file(x, r.u32(0x150), 1), wide = in_file(x, r.u32(0x154), 2);
    if (path != kNowhere) x.debug_path = r.text(path, kLongestPath);
    if (name != kNowhere) x.debug_file = r.text(name, kLongestPath);
    if (wide != kNowhere) x.debug_file_unicode = r.utf16(wide, unsigned(kLongestPath));
}

std::span<const uint8_t> inserted_file(std::span<const uint8_t> file, const Xbe& x, std::string_view name) {
    for (const XbeSection& s : x.sections) if (s.name == name) return file.subspan(s.file_offset, s.file_size);
    return {};
}

}  // namespace nue::legacy::xbox::loader
