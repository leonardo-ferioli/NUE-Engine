#include "tool/options.hpp"

#define TOML_EXCEPTIONS 0
#include <toml++/toml.hpp>

#include <cstdlib>
#include <fstream>

#include <functional>

namespace nue::legacy::arm::tool {
namespace {
using Reader = std::function<bool(const toml::node&)>;

Reader flag(bool& to) { return [&to](const toml::node& n) { if (const auto v = n.value<bool>()) { to = *v; return true; } return false; }; }
Reader number(uint32_t& to) { return [&to](const toml::node& n) { if (const auto v = n.value<int64_t>()) { to = uint32_t(*v); return true; } return false; }; }
Reader addresses(std::set<uint64_t>& to) {
    return [&to](const toml::node& n) {
        const toml::array* list = n.as_array();
        if (!list) return false;
        for (const toml::node& e : *list) { const auto v = e.value<int64_t>(); if (!v) return false; to.insert(uint64_t(*v)); }
        return true;
    };
}
template <class E> Reader word(E& to, std::map<std::string, E> words) {
    return [&to, words](const toml::node& n) {
        const auto v = n.value<std::string>();
        if (!v || !words.count(*v)) return false;
        to = words.at(*v);
        return true;
    };
}
}  // namespace

bool read_options(const std::filesystem::path& path, Options& o, std::string* error) {
    const auto give = [&](const std::string& what) { if (error) *error = path.string() + ": " + what; return false; };
    const toml::parse_result parsed = toml::parse_file(path.string());
    if (!parsed) return give(std::string(parsed.error().description()));
    const std::filesystem::path folder = path.parent_path();
    const auto file = [&](std::filesystem::path& to) -> Reader { return [&to, folder](const toml::node& n) { if (const auto v = n.value<std::string>()) { to = folder / *v; return true; } return false; }; };
    // [[function]] and [[data]]: address, size
    const auto ranges = [](std::map<uint64_t, uint64_t>& to) -> Reader {
        return [&to](const toml::node& n) {
            const toml::array* list = n.as_array();
            if (!list) return false;
            for (const toml::node& e : *list) {
                const toml::table* t = e.as_table();
                const auto address = t ? (*t)["address"].value<int64_t>() : std::nullopt, size = t ? (*t)["size"].value<int64_t>() : std::nullopt;
                if (!address || !size) return false;
                to[uint64_t(*address)] = uint64_t(*size);
            }
            return true;
        };
    };
    const std::map<std::string, Reader, std::less<>> keys = {
        {"program", file(o.program)}, {"out", file(o.out)}, {"files", number(o.files)}, {"comments", flag(o.comments)}, {"allow_problems", flag(o.allow_problems)},
        {"entries", addresses(o.entries)}, {"entries_file", file(o.entries_file)}, {"function", ranges(o.functions)}, {"data", ranges(o.data)},
        {"no_return", addresses(o.no_return)}, {"landing_points", addresses(o.landing_points)},
        {"landings", word<Landings>(o.landings, {{"none", Landings::None}, {"auto", Landings::Auto}, {"all", Landings::All}})},
        {"safe_points", word<SafePoints>(o.safe_points, {{"none", SafePoints::None}, {"loops", SafePoints::Loops}, {"blocks", SafePoints::Blocks}})},
        {"memory", word<bool>(o.flat_memory, {{"flat", true}, {"pages", false}})}, {"extents", flag(o.extents)}, {"check_returns", flag(o.check_returns)},
        {"registers_as_locals", flag(o.registers_as_locals)}, {"vectors_as_locals", flag(o.vectors_as_locals)},
        {"cycles", [&](const toml::node& n) {
            const toml::table* t = n.as_table();
            if (!t) return false;
            for (const auto& [key, v] : *t) { const auto c = v.value<int64_t>(); if (!c) return false; o.cycles[std::string(key.str())] = uint32_t(*c); }
            return true;
        }},
        {"switch", [&](const toml::node& n) {                                     // [[switch]] at, targets
            const toml::array* list = n.as_array();
            if (!list) return false;
            for (const toml::node& e : *list) {
                const toml::table* t = e.as_table();
                const auto at = t ? (*t)["at"].value<int64_t>() : std::nullopt;
                const toml::array* targets = t ? (*t)["targets"].as_array() : nullptr;
                if (!at || !targets) return false;
                for (const toml::node& x : *targets) { const auto v = x.value<int64_t>(); if (!v) return false; o.switches[uint64_t(*at)].push_back(uint64_t(*v)); }
            }
            return true;
        }},
    };
    for (const auto& [key, node] : parsed.table()) {
        const auto k = keys.find(key.str());
        if (k == keys.end()) return give("unknown option " + std::string(key.str()));
        if (!k->second(node)) return give("wrong kind of value for " + std::string(key.str()));
    }
    if (o.program.empty() || o.out.empty()) return give("program and out are needed");
    if (o.files == 0) return give("files must be 1 or more");
    if (!o.entries_file.empty()) {
        std::ifstream in(o.entries_file);
        if (!in) return give("cannot read " + o.entries_file.string());
        std::string line;
        while (std::getline(in, line)) { char* end = nullptr; const uint64_t v = std::strtoull(line.c_str(), &end, 16); if (end != line.c_str()) o.entries.insert(v); }
    }
    return true;
}

}  // namespace nue::legacy::arm::tool
