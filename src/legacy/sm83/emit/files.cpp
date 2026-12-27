#include "emit/files.hpp"
#include "emit/emit_text.hpp"
#include "nue_legacy/sm83/program.hpp"

#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <system_error>

namespace nue::legacy::sm83::recomp {

const char* const kWritten = "// Written by nue_sm83_recomp: the next run writes it again.\n";

static bool read(const std::string& path, std::string* out) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    out->assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    return !f.bad();
}

std::string bank_file(const std::string& stem, unsigned bank) { return stem + print(".bank_%03u.cpp", bank); }

bool write_file(const std::string& path, const std::string& text) {
    std::string before;
    if (read(path, &before) && before == text) return true;
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    f.write(text.data(), std::streamsize(text.size()));
    f.close();                                                     // a full disk shows here
    return !f.fail();
}

void remove_other_banks(const std::string& stem, const std::set<unsigned>& written) {
    for (unsigned bank = 0; bank < kBanks; ++bank) {
        if (written.count(bank)) continue;
        const std::string path = bank_file(stem, bank);
        std::string text;
        if (!read(path, &text) || text.compare(0, std::strlen(kWritten), kWritten) != 0) continue;
        std::error_code ignored;
        std::filesystem::remove(path, ignored);
    }
}

}  // namespace nue::legacy::sm83::recomp
