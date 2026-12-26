// The file, and which reader takes it (image.h).
#include "image.h"

#include <cstdio>

namespace nue::x64recomp {

bool read_file(const std::string& path, std::vector<uint8_t>& out, std::string& error) {
    out.clear();
    std::FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) { error = "unable to open " + path; return false; }
    uint8_t part[65536];
    for (size_t n; (n = std::fread(part, 1, sizeof part, f)) != 0;) out.insert(out.end(), part, part + n);
    const bool good = std::ferror(f) == 0;
    std::fclose(f);
    if (!good) { error = "unable to read " + path; return false; }
    return true;
}

bool read_image(const std::string& path, bool raw, Image& out, std::string& error) {
    std::vector<uint8_t> file;
    if (!read_file(path, file, error)) return false;
    out.path = path;
    const auto begins = [&](std::initializer_list<uint8_t> bytes) { size_t i = 0; for (const uint8_t b : bytes) if (i >= file.size() || file[i++] != b) return false; return true; };
    if (raw) return read_raw(file, out, error);
    if (begins({'M', 'Z'})) return read_pe(file, out, error);
    if (begins({0x7F, 'E', 'L', 'F'}) || begins({0x4F, 0x15, 0x3D, 0x1D})) return read_elf(file, out, error);
    error = path + " is neither a PE nor an ELF image (a raw piece of code needs --raw)";
    return false;
}

}  // namespace nue::x64recomp
