// nue_xbox_unpack <default.xbe> <folder> [name]: the program folder nue_x86_recomp reads, and on the console what the executable says of itself.
#include "nue_legacy/xbox/loader/xbe.hpp"

#include <cstdio>
#include <fstream>
#include <iterator>

int main(int argc, char** argv) {
    using namespace nue::legacy::xbox::loader;
    if (argc < 3) return std::fprintf(stderr, "usage: nue_xbox_unpack <default.xbe> <folder> [name]\n"), 2;
    std::ifstream in(argv[1], std::ios::binary);
    const std::vector<char> bytes{std::istreambuf_iterator<char>(in), {}};
    if (!in) return std::fprintf(stderr, "ERROR: cannot read %s\n", argv[1]), 1;
    const std::span<const uint8_t> file(reinterpret_cast<const uint8_t*>(bytes.data()), bytes.size());
    Xbe x;
    std::string error;
    if (!parse(file, x, &error) || !nue::legacy::x86::save(to_program(file, x, argc > 3 ? argv[3] : "game"), argv[2], &error)) return std::fprintf(stderr, "ERROR: %s\n", error.c_str()), 1;
    std::printf("%s (%08X, version %u), entry %08X, %zu imports\n", x.certificate.title_name.c_str(), unsigned(x.certificate.title_id), unsigned(x.certificate.version), unsigned(x.entry), x.imports.size());
    for (const XbeSection& s : x.sections) std::printf("  %-10s %08X %8X%s%s\n", s.name.c_str(), unsigned(s.address), unsigned(s.size), s.flags & kSectionExecutable ? " code" : "", s.flags & kSectionPreload ? "" : " on demand");
    for (const XbeLibrary& l : x.libraries) std::printf("  library %s %u.%u.%u\n", l.name.c_str(), l.major, l.minor, l.build);
    return 0;
}
