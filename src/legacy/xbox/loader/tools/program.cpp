#include "nue_legacy/xbox/loader/xbe.hpp"
#include "unpack.hpp"

#include <cstdio>

namespace nue::legacy::xbox::loader::tool {

int unpack_program(std::span<const uint8_t> file, const std::string& from, const std::filesystem::path& folder, const std::string& name) {
    Xbe x;
    std::string error;
    if (!parse(file, x, &error) || !x86::save(to_program(file, x, name), folder, &error)) return std::fprintf(stderr, "ERROR: %s: %s\n", from.c_str(), error.c_str()), 1;
    std::printf("%s: %s (%08X, version %u), entry %08X, %zu imports -> %s, as \"%s\"\n", from.c_str(), x.certificate.title_name.c_str(), unsigned(x.certificate.title_id), unsigned(x.certificate.version), unsigned(x.entry),
                x.imports.size(), utf8(folder).c_str(), name.c_str());
    for (const XbeSection& s : x.sections) std::printf("  %-10s %08X %8X%s%s\n", s.name.c_str(), unsigned(s.address), unsigned(s.size), s.flags & kSectionExecutable ? " code" : "", s.flags & kSectionPreload ? "" : " on demand");
    for (const XbeLibrary& l : x.libraries) std::printf("  library %s %u.%u.%u\n", l.name.c_str(), l.major, l.minor, l.build);
    for (const XbeLibrary& l : x.features) std::printf("  feature %s %u.%u.%u\n", l.name.c_str(), l.major, l.minor, l.build);
    if (x.tls_directory) std::printf("  thread-local storage: %u bytes and %u zeros for each thread\n", unsigned(x.tls.data_end - x.tls.data_begin), unsigned(x.tls.zero_fill));
    if (!x.debug_path.empty()) std::printf("  built as %s\n", x.debug_path.c_str());
    if (const size_t bytes = inserted_file(file, x).size()) std::printf("  a title image of %zu bytes\n", bytes);
    return 0;
}

std::string utf8(const std::filesystem::path& path) { const std::u8string s = path.u8string(); return {s.begin(), s.end()}; }
std::filesystem::path from_utf8(const std::string& text) { return std::filesystem::path(std::u8string(text.begin(), text.end())); }

}  // namespace nue::legacy::xbox::loader::tool
