#include "nue_legacy/xbox/loader/disc_programs.hpp"

#include <algorithm>
#include <map>
#include <set>

namespace nue::legacy::xbox::loader {
namespace {
constexpr std::string_view kExtension = ".XBE";                     // as in DiscEntry::key

// Lower case letters, digits, and one _ for whatever else there is between them.
std::string identifier(std::string_view text) {
    std::string s;
    for (const char c : text) {
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) s += c;
        else if (c >= 'A' && c <= 'Z') s += char(c + 32);
        else if (!s.empty() && s.back() != '_') s += '_';
    }
    while (!s.empty() && s.back() == '_') s.pop_back();
    return s.empty() || s.front() <= '9' ? "xbe" + s : s;
}
std::string_view without_extension(std::string_view s) { return s.substr(0, s.size() - kExtension.size()); }
}  // namespace

std::vector<DiscProgram> find_programs(const Disc& disc, const std::string& prefix) {
    std::vector<DiscProgram> programs;
    for (const DiscEntry& e : disc.all()) if (!e.directory() && e.key.size() > kExtension.size() && std::string_view(e.key).ends_with(kExtension)) programs.push_back({disc.path(e), {}, &e});
    const DiscEntry* first = disc.find("default.xbe");
    std::sort(programs.begin(), programs.end(), [first](const DiscProgram& a, const DiscProgram& b) {
        return a.file == first || b.file == first ? a.file == first && b.file != first : a.path < b.path;
    });

    std::map<std::string, unsigned> times;                          // how many files give this name
    for (const DiscProgram& p : programs) ++times[identifier(without_extension(p.file->name))];
    std::set<std::string> taken;
    for (DiscProgram& p : programs) {
        std::string name = identifier(without_extension(p.file->name));
        if (times[name] > 1) name = identifier(without_extension(p.path));
        if (!prefix.empty()) name = prefix + "_" + name;
        p.name = name;
        for (unsigned n = 2; !taken.insert(p.name).second; ++n) p.name = name + "_" + std::to_string(n);
    }
    return programs;
}

}  // namespace nue::legacy::xbox::loader
