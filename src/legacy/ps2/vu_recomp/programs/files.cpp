// A folder of programs (programs.hpp).
#include "nue_legacy/ps2/vu_recomp/programs.hpp"

#include "nue/core.h"
#include "nue_legacy/mips/module.hpp"
#include "runtime/jumps.hpp"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <mutex>
#include <set>
#include <utility>

namespace nue::legacy::ps2::vu_recomp {

namespace {

bool read_file(const std::filesystem::path& path, std::vector<uint8_t>& out) {
    std::FILE* const f = std::fopen(path.string().c_str(), "rb");
    if (!f) return false;
    uint8_t part[4096];
    while (const size_t n = std::fread(part, 1, sizeof part, f)) out.insert(out.end(), part, part + n);
    const bool good = std::ferror(f) == 0;
    std::fclose(f);
    return good;
}

// The name says everything but the code
bool parse_name(const std::string& name, ProgramCode& p) {
    unsigned unit = 0, start = 0, begin = 0;
    unsigned long long hash = 0;
    int end = 0;
    if (std::sscanf(name.c_str(), "vu%1u_%4x_%4x_%16llx%n", &unit, &start, &begin, &hash, &end) != 4 || size_t(end) != name.size() || unit > 1) return false;
    p.name = name;
    p.unit = unit;
    p.start = start;
    p.begin = begin;
    return true;
}

std::vector<uint32_t> read_targets(const std::filesystem::path& path) {
    std::vector<uint8_t> bytes;
    std::vector<uint32_t> targets;
    if (!read_file(path, bytes)) return targets;
    bytes.push_back(0);
    const char* text = reinterpret_cast<const char*>(bytes.data());
    unsigned target = 0;
    for (int read = 0; std::sscanf(text, " %x%n", &target, &read) == 1; text += read) targets.push_back(target);
    return targets;
}

struct Jumps {
    std::mutex mutex;
    std::string folder;
    std::set<std::pair<std::string, uint32_t>> told;
};
Jumps& jumps() {
    static Jumps j;
    return j;
}

}  // namespace

std::string program_name(unsigned unit, uint32_t start, uint32_t begin, std::span<const uint8_t> code) {
    char text[64];
    std::snprintf(text, sizeof text, "vu%u_%04x_%04x_%016llx", unit, unsigned(start), unsigned(begin), static_cast<unsigned long long>(mips::code_hash(code.data(), uint32_t(code.size()))));
    return text;
}

bool write_program(const std::string& folder, unsigned unit, uint32_t start, uint32_t begin, std::span<const uint8_t> code) {
    namespace fs = std::filesystem;
    std::error_code ignored;
    fs::create_directories(folder, ignored);
    const fs::path path = fs::path(folder) / (program_name(unit, start, begin, code) + ".bin");
    if (fs::exists(path, ignored)) return true;                  // the hash is in the name
    std::FILE* const f = std::fopen(path.string().c_str(), "wb");
    bool good = f != nullptr;
    if (f) {
        good = std::fwrite(code.data(), 1, code.size(), f) == code.size();
        good = std::fclose(f) == 0 && good;
    }
    if (!good) nue_log_write(NUE_LOG_WARN, "ps2.vu_recomp", nullptr, 0, "cannot write %s", path.string().c_str());
    return good;
}

bool read_programs(const std::string& folder, std::vector<ProgramCode>& out, std::string& error) {
    namespace fs = std::filesystem;
    std::error_code failed;
    std::vector<fs::path> paths;
    for (fs::directory_iterator it(folder, failed), end; !failed && it != end; it.increment(failed)) if (it->path().extension() == ".bin") paths.push_back(it->path());
    if (failed) { error = "cannot read the folder " + folder + ": " + failed.message(); return false; }
    std::sort(paths.begin(), paths.end());
    for (const fs::path& path : paths) {
        ProgramCode p;
        if (!parse_name(path.stem().string(), p)) continue;
        if (!read_file(path, p.code)) { error = "cannot read " + path.string(); return false; }
        if (program_name(p.unit, p.start, p.begin, p.code) != p.name) { error = path.string() + " is not what its name says: the hash of its bytes is another one"; return false; }
        fs::path beside = path;
        p.targets = read_targets(beside.replace_extension(".targets"));
        out.push_back(std::move(p));
    }
    return true;
}

void collect_targets(const std::string& folder) {
    Jumps& j = jumps();
    const std::lock_guard<std::mutex> lock(j.mutex);
    j.folder = folder;
    j.told.clear();
}

void unknown_jump(const TranslatedProgram& program, unsigned unit, uint32_t at, uint32_t target) {
    Jumps& j = jumps();
    const std::lock_guard<std::mutex> lock(j.mutex);
    if (!j.told.insert({program.name, target}).second) return;
    nue_log_write(NUE_LOG_WARN, "ps2.vu_recomp", nullptr, 0, "unit %u: the translation of %s has no place for a jump to %04X (before %04X): the rest of the program is interpreted", unit, program.name, target, at);
    if (j.folder.empty()) return;
    namespace fs = std::filesystem;
    const fs::path path = fs::path(j.folder) / (std::string(program.name) + ".targets");
    const std::vector<uint32_t> known = read_targets(path);
    if (std::find(known.begin(), known.end(), target) != known.end()) return;
    std::error_code ignored;
    fs::create_directories(j.folder, ignored);
    std::FILE* const f = std::fopen(path.string().c_str(), "ab");
    bool good = f != nullptr;
    if (f) {
        good = std::fprintf(f, "%04x\n", unsigned(target)) > 0;
        good = std::fclose(f) == 0 && good;
    }
    if (!good) nue_log_write(NUE_LOG_WARN, "ps2.vu_recomp", nullptr, 0, "cannot write %s", path.string().c_str());
}

}  // namespace nue::legacy::ps2::vu_recomp
