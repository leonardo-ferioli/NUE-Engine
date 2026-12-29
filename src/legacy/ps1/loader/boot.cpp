#include "nue_legacy/ps1/loader/boot.hpp"

namespace nue::legacy::ps1 {

std::string disc_path(const std::string& path) {
    size_t begin = path.find(':');
    begin = begin == std::string::npos ? 0 : begin + 1;
    while (begin < path.size() && (path[begin] == '\\' || path[begin] == '/')) ++begin;         // discs have "cdrom:\\A", "cdrom:A" and even "cdrom:\\\\A"
    std::string out = path.substr(begin);
    for (char& c : out) if (c == '\\') c = '/';
    return out;
}

bool read_boot_file(const disc::FileSystem& files, BootFile* out, std::string* error) {
    BootFile boot;
    std::vector<uint8_t> text;
    const bool described = files.read_all("SYSTEM.CNF", &text);
    if (described) boot.cnf = parse_system_cnf(std::string(text.begin(), text.end()));
    boot.path = disc_path(boot.cnf.boot);
    disc::File file;
    const bool there = files.find(boot.path, &file) && !file.folder;
    if (!there || !files.read_all(boot.path, &boot.bytes)) {
        if (error) *error = (described ? "SYSTEM.CNF starts " : "the disc has no SYSTEM.CNF, so it starts ") + boot.path + (there ? ", which cannot be read" : ", which is not on the disc");
        return false;
    }
    if (out) *out = std::move(boot);
    return true;
}

}  // namespace nue::legacy::ps1
