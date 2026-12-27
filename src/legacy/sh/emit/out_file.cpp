#include "emit/out_file.hpp"

#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <system_error>

namespace nue::legacy::sh::recomp {

const char* const kWritten = "// Written by nue_sh_recomp: the next run writes it again.\n";

static bool read(const std::string& path, std::string* out) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    out->assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    return !f.bad();
}

bool write_file(const std::string& path, const std::string& text) {
    std::string before;
    if (read(path, &before) && before == text) return true;
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    f.write(text.data(), std::streamsize(text.size()));
    f.close();                                                   // a full disk shows here
    return !f.fail();
}

void remove_files_from(const std::string& stem, unsigned n) {
    for (;; ++n) {
        const std::string path = stem + "." + std::to_string(n) + ".cpp";
        std::string text;
        if (!read(path, &text) || text.compare(0, std::strlen(kWritten), kWritten) != 0) return;
        std::error_code gone;
        if (!std::filesystem::remove(path, gone)) return;
    }
}

}  // namespace nue::legacy::sh::recomp
