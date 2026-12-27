#include "nue_legacy/xbox/loader/disc_programs.hpp"
#include "unpack.hpp"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <utility>

namespace nue::legacy::xbox::loader::tool {
namespace {
constexpr size_t kPiece = 1u << 20;

int failed(const std::string& text) { return std::fprintf(stderr, "ERROR: %s\n", text.c_str()), 1; }

bool write(const Disc& disc, const DiscEntry& file, const std::filesystem::path& to, std::vector<uint8_t>& piece) {
    std::ofstream out(to, std::ios::binary | std::ios::trunc);
    for (uint64_t at = 0; out && at < file.size;) {
        size_t got = 0;
        if (!disc.read(file, at, piece.data(), piece.size(), &got) || got == 0) return false;
        out.write(reinterpret_cast<const char*>(piece.data()), std::streamsize(got));
        at += got;
    }
    out.close();
    return bool(out);
}
}  // namespace

int unpack_disc(const std::filesystem::path& image, const std::filesystem::path& folder, const std::string& name, const std::string& only) {
    Disc disc;
    std::string error;
    if (!Disc::open_file(utf8(image), disc, &error)) return failed(utf8(image) + " is neither an executable of the Xbox nor a disc image: " + error);
    std::vector<DiscProgram> programs = find_programs(disc, name);
    if (!only.empty()) {
        const DiscEntry* wanted = disc.find(only);
        std::erase_if(programs, [wanted](const DiscProgram& p) { return p.file != wanted; });
        if (programs.empty()) return failed("no executable " + only + " on the disc");
    }
    if (programs.empty()) return failed("no executable (*.xbe) on the disc");

    const bool several = programs.size() > 1;
    int result = 0;
    for (const DiscProgram& p : programs) {
        std::vector<uint8_t> file;
        if (!disc.load(*p.file, file)) result = failed("cannot read " + p.path + " from the image");
        else if (several) result |= unpack_program(file, p.path, folder / from_utf8(p.name), p.name);
        else result |= unpack_program(file, p.path, folder, name.empty() ? "game" : name);
    }
    return result;
}

int list_disc(const std::filesystem::path& image) {
    Disc disc;
    std::string error;
    if (!Disc::open_file(utf8(image), disc, &error)) return failed(error);
    std::vector<std::pair<std::string, const DiscEntry*>> files;
    for (const DiscEntry& e : disc.all().subspan(1)) files.emplace_back(disc.path(e), &e);
    std::sort(files.begin(), files.end());
    for (const auto& [path, e] : files) {
        if (e->directory()) std::printf("%10s  %s/\n", "", path.c_str());
        else std::printf("%10u  %s\n", unsigned(e->size), path.c_str());
    }
    std::printf("%zu files and folders; the title's partition begins at %llX\n", files.size(), static_cast<unsigned long long>(disc.partition()));
    return 0;
}

int extract_disc(const std::filesystem::path& image, const std::filesystem::path& folder) {
    Disc disc;
    std::string error;
    if (!Disc::open_file(utf8(image), disc, &error)) return failed(error);
    std::vector<uint8_t> piece(kPiece);
    uint64_t bytes = 0;
    size_t files = 0;
    for (const DiscEntry& e : disc.all()) {                         // a folder comes before what is in it
        const std::string path = disc.path(e);
        const std::filesystem::path to = path.empty() ? folder : folder / from_utf8(path);
        if (e.directory()) {
            std::error_code code;
            std::filesystem::create_directories(to, code);
            if (code) return failed("cannot make the folder " + utf8(to));
            continue;
        }
        if (!write(disc, e, to, piece)) return failed("cannot write " + utf8(to));
        bytes += e.size;
        ++files;
    }
    std::printf("%zu files, %llu bytes -> %s\n", files, static_cast<unsigned long long>(bytes), utf8(folder).c_str());
    return 0;
}

}  // namespace nue::legacy::xbox::loader::tool
