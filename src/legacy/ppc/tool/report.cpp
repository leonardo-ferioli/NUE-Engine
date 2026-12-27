#include "tool/report.hpp"

#include <algorithm>
#include <map>

namespace nue::legacy::ppc::tool {
namespace {
bool hex(char c) { return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'F') || (c >= 'a' && c <= 'f'); }
}  // namespace

std::string kind_of(const std::string& problem) {
    std::string s = problem;
    if (s.size() > 10 && std::all_of(s.begin(), s.begin() + 8, hex) && s.compare(8, 2, ": ") == 0) s.erase(0, 10);
    // An instruction: its name counts, its operands do not.
    for (const std::string mark : {"cannot translate ", "no instruction of "})
        if (s.starts_with(mark)) {
            size_t name = mark.size();
            if (const size_t colon = s.find(": ", name); colon != std::string::npos && mark[0] == 'n') name = colon + 2;
            const size_t end = s.find(' ', name);
            return end == std::string::npos ? s : s.substr(0, end);
        }
    // Numbers of an address or a word become dots.
    std::string kind;
    for (size_t at = 0; at < s.size();) {
        size_t end = at;
        while (end < s.size() && hex(s[end])) ++end;
        if (end - at == 8) { kind += "..."; at = end; continue; }
        if (end == at) ++end;
        kind.append(s, at, end - at);
        at = end;
    }
    return kind;
}

std::string report(const std::vector<std::string>& problems, size_t shown) {
    std::map<std::string, std::vector<const std::string*>> kinds;
    for (const std::string& p : problems) kinds[kind_of(p)].push_back(&p);
    std::vector<const decltype(kinds)::value_type*> order;
    for (const auto& k : kinds) order.push_back(&k);
    std::stable_sort(order.begin(), order.end(), [](const auto* a, const auto* b) { return a->second.size() > b->second.size(); });
    std::string text;
    for (const auto* k : order) {
        text += std::to_string(k->second.size()) + " x " + k->first + "\n";
        for (size_t n = 0; n < k->second.size() && n < shown; ++n) text += "    " + *k->second[n] + "\n";
        if (k->second.size() > shown) text += "    ... and " + std::to_string(k->second.size() - shown) + " more\n";
    }
    return text;
}

}  // namespace nue::legacy::ppc::tool
