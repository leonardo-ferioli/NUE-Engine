// What the layer has of what a program imports.   nue_xone_imports <program or DLL>...
// Prints a table in Markdown: one line per function, with its state (docs/LEGACY_XONE.md). Several files make one table. Reads only the import tables; runs nothing.
#include "nue_legacy/xone/library.hpp"

#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <set>
#include <string>
#include <vector>

using namespace nue::legacy::xone;
namespace {

struct Program {
    std::vector<uint8_t> file, image;
    template <class T> T at(uint64_t rva) const { T v{}; if (rva + sizeof v <= image.size()) std::memcpy(&v, image.data() + rva, sizeof v); return v; }
    std::string text(uint64_t rva) const { std::string s; while (rva < image.size() && image[rva] && s.size() < 1000) s += char(image[rva++]); return s; }
    uint32_t directory(unsigned i) const { return i < at<uint32_t>(optional + 108) ? at<uint32_t>(optional + 112 + 8 * i) : 0; }
    uint32_t optional = 0;
    bool load(const char* path) {
        std::ifstream f(path, std::ios::binary);
        file.assign(std::istreambuf_iterator<char>(f), {});
        const auto raw = [&](size_t o) { uint32_t v = 0; if (o + 4 <= file.size()) std::memcpy(&v, file.data() + o, 4); return v; };
        const uint32_t pe = raw(0x3C);
        if (file.size() < 0x200 || (raw(0) & 0xFFFF) != 0x5A4D || raw(pe) != 0x4550 || (raw(pe + 4) & 0xFFFF) != 0x8664) return false;
        optional = pe + 24;
        const uint32_t size = raw(optional + 56), headers = raw(optional + 60), sections = raw(pe + 4) >> 16;
        if (size > 1u << 30 || headers > file.size()) return false;
        image.assign(size, 0);
        std::memcpy(image.data(), file.data(), std::min<size_t>(headers, size));
        size_t s = optional + (raw(pe + 20) & 0xFFFF);
        for (uint32_t i = 0; i < sections; ++i, s += 40) {
            const uint64_t to = raw(s + 12), bytes = raw(s + 16), from = raw(s + 20);
            if (from + bytes <= file.size() && to + bytes <= size) std::memcpy(image.data() + to, file.data() + from, size_t(bytes));
        }
        return true;
    }
};
using Wanted = std::map<std::string, std::set<std::string>>;        // library -> names, or #ordinal
void names(const Program& p, uint32_t table, const std::string& library, Wanted& out) {
    for (uint64_t t = table; const uint64_t e = p.at<uint64_t>(t); t += 8) {
        char number[16];
        std::snprintf(number, sizeof number, "#%u", unsigned(e & 0xFFFF));
        out[library].insert(e >> 63 ? std::string(number) : p.text(uint32_t(e) + 2));
    }
}
std::string lower(std::string s) { for (char& c : s) if (c >= 'A' && c <= 'Z') c = char(c + 32); return s; }

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) { std::fprintf(stderr, "nue_xone_imports <program or DLL>...\n"); return 2; }
    add_builtin_libraries();
    Wanted wanted;
    for (int i = 1; i < argc; ++i) {
        Program p;
        if (!p.load(argv[i])) { std::fprintf(stderr, "%s: not an x86-64 program\n", argv[i]); return 1; }
        if (uint32_t d = p.directory(1)) for (; p.at<uint32_t>(d + 12); d += 20) names(p, p.at<uint32_t>(d) ? p.at<uint32_t>(d) : p.at<uint32_t>(d + 16), lower(p.text(p.at<uint32_t>(d + 12))), wanted);
        if (uint32_t d = p.directory(13)) for (; p.at<uint32_t>(d + 4); d += 32) names(p, p.at<uint32_t>(d + 16), lower(p.text(p.at<uint32_t>(d + 4))), wanted);
    }
    int total[3] = {};
    for (const auto& [library, functions] : wanted) {
        int counts[3] = {};
        std::string lines;
        for (const auto& name : functions) {
            const Export* e = name[0] == '#' ? find_export(library.c_str(), uint16_t(std::strtoul(name.c_str() + 1, nullptr, 10))) : find_export(library.c_str(), name.c_str());
            const Status s = e ? e->status : Status::Missing;
            ++counts[int(s)]; ++total[int(s)];
            lines += "| `" + name + "`" + (e && name[0] == '#' ? std::string(" ") + e->name : "") + " | " + (s == Status::Done ? "done" : s == Status::Accepted ? "accepted" : "missing") + " | " + (e && e->note ? e->note : "") + " |\n";
        }
        std::printf("#### `%s`: %d done, %d accepted, %d missing\n\n| Function | State | Notes |\n|---|---|---|\n%s\n", library.c_str(), counts[0], counts[1], counts[2], lines.c_str());
    }
    std::printf("Total: %d done, %d accepted, %d missing.\n", total[0], total[1], total[2]);
    return 0;
}
