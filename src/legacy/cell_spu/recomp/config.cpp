// The configuration file. README.md lists the keys; an unknown one is an error, because a misspelt option that does nothing costs an afternoon.
#include "recomp/unit.hpp"

#define TOML_EXCEPTIONS 0
#include <toml++/toml.hpp>

#include <functional>

namespace nue::legacy::cell_spu::tool {
namespace {
using Reader = std::function<bool(const toml::node&)>;
using Keys = std::map<std::string, Reader, std::less<>>;

bool read_number(const toml::node& n, uint32_t& to, int64_t most) {
    const auto v = n.value<int64_t>();
    if (!v || *v < 0 || *v > most) return false;
    to = uint32_t(*v);
    return true;
}
bool read_place(const toml::node& n, uint32_t& to) { return read_number(n, to, kLocalStore - 4) && to % 4 == 0; }

Reader flag(bool& to) { return [&to](const toml::node& n) { if (const auto v = n.value<bool>()) { to = *v; return true; } return false; }; }
Reader number(uint32_t& to, int64_t most) { return [&to, most](const toml::node& n) { return read_number(n, to, most); }; }
Reader place(std::optional<uint32_t>& to) { return [&to](const toml::node& n) { uint32_t v = 0; if (!read_place(n, v)) return false; to = v; return true; }; }
template <class Take> Reader list(Take take) {
    return [take](const toml::node& n) {
        const toml::array* all = n.as_array();
        if (!all) return false;
        for (const toml::node& one : *all) if (!take(one)) return false;
        return true;
    };
}
Reader places(std::set<uint32_t>& to) { return list([&to](const toml::node& n) { uint32_t v = 0; return read_place(n, v) && (to.insert(v), true); }); }
Reader numbers(std::set<uint32_t>& to) { return list([&to](const toml::node& n) { uint32_t v = 0; return read_number(n, v, 0xFFFF) && (to.insert(v), true); }); }

bool read_table(const toml::table& table, const Keys& keys, const std::string& where, std::string& what) {
    for (const auto& [key, node] : table) {
        const auto k = keys.find(key.str());
        if (k == keys.end()) what = "unknown option " + std::string(key.str()) + " in " + where;
        else if (!k->second(node)) what = "wrong value for " + std::string(key.str()) + " in " + where;
        else continue;
        return false;
    }
    return true;
}
bool is_name(const std::string& s) {                // of a C++ function
    const auto letter = [](char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; };
    if (s.empty() || !letter(s[0])) return false;
    for (const char c : s) if (!letter(c) && !(c >= '0' && c <= '9')) return false;
    return true;
}
}  // namespace

bool read_options(const std::filesystem::path& path, Options& o, std::string* error) {
    const auto give = [&](const std::string& what) { if (error) *error = path.string() + ": " + what; return false; };
    toml::parse_result parsed = toml::parse_file(path.string());
    if (!parsed) return give(std::string(parsed.error().description()));
    const std::filesystem::path folder = path.parent_path();
    const auto file = [&](std::filesystem::path& to) -> Reader { return [&to, folder](const toml::node& n) { if (const auto v = n.value<std::string>()) { to = folder / *v; return true; } return false; }; };
    const Reader end = [&o](const toml::node& n) { uint32_t v = 0; if (!read_number(n, v, kLocalStore) || v % 4) return false; o.end = v; return true; };
    const Keys keys = {
        {"file", file(o.file)}, {"out", file(o.out)}, {"files", number(o.files, 4096)},
        {"name", [&o](const toml::node& n) { const auto v = n.value<std::string>(); if (v) o.name = *v; return v && is_name(*v); }},
        {"address", place(o.address)}, {"entry", place(o.entry)}, {"end", end}, {"relocatable", flag(o.relocatable)},
        {"segments", numbers(o.segments)}, {"functions", places(o.functions)}, {"entries", places(o.entries)}, {"outside", places(o.outside)},
        {"comments", flag(o.comments)}, {"allow_unresolved", flag(o.allow_unresolved)}, {"bytes", flag(o.bytes)}, {"loop_checks", flag(o.loop_checks)}, {"exact_float", flag(o.exact_float)},
        {"float_flags", [&o](const toml::node& n) { const auto v = n.value<bool>(); if (v) o.float_flags = *v; return bool(v); }},
    };
    const toml::table& all = parsed.table();
    std::string what;
    for (const auto& [key, node] : all) {
        const std::string name(key.str());
        if (name != "main" && name != "table") return give("unknown table " + name);
        if (name == "main" ? !node.is_table() : !node.is_array_of_tables()) return give(name == "main" ? "[main] is a table" : "[[table]] has two brackets: there may be several");
    }
    if (const toml::table* main = all["main"].as_table()) if (!read_table(*main, keys, "[main]", what)) return give(what);
    if (o.file.empty() || o.out.empty()) return give("[main] needs file and out");
    if (o.files == 0) return give("files must be 1 or more");
    if (const toml::array* tables = all["table"].as_array())
        for (const toml::node& n : *tables) {
            std::optional<uint32_t> at, address;
            TableOption t;
            const Keys table_keys = {{"at", place(at)}, {"address", place(address)}, {"count", number(t.count, kWords)}, {"base", number(t.base, 0xFFFFFFFFll)},
                                     {"labels", list([&t](const toml::node& l) { uint32_t v = 0; return read_place(l, v) && (t.labels.push_back(v), true); })}};
            if (!read_table(*n.as_table(), table_keys, "[[table]]", what)) return give(what);
            if (!at || t.labels.empty() == (!address || !t.count)) return give("[[table]] needs at, and either labels or address and count");
            t.address = address.value_or(0);
            o.tables[*at] = std::move(t);
        }
    return true;
}

}  // namespace nue::legacy::cell_spu::tool
