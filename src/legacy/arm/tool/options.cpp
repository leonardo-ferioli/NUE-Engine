#include "tool/options.hpp"

#define TOML_EXCEPTIONS 0
#include <toml++/toml.hpp>

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <string_view>

namespace nue::legacy::arm::tool {
namespace {

// Puts the value of a key where it belongs and answers "", or says what it has to be. `where` is then the element that is wrong, for its line.
using Reader = std::function<std::string(const toml::node& n, const toml::node*& where)>;

constexpr const char* kAddress = "an address (0x08000000), not negative";

bool number(const toml::node& n, uint64_t& to, uint64_t most = uint64_t(INT64_MAX)) {
    if (!n.is_integer()) return false;
    const int64_t v = n.as_integer()->get();
    if (v < 0 || uint64_t(v) > most) return false;
    to = uint64_t(v);
    return true;
}

Reader flag(bool& to) {
    return [&to](const toml::node& n, const toml::node*&) -> std::string {
        if (!n.is_boolean()) return "true or false";
        to = n.as_boolean()->get();
        return {};
    };
}
Reader count(uint32_t& to, uint32_t least, const char* wanted) {
    return [&to, least, wanted](const toml::node& n, const toml::node*&) -> std::string {
        uint64_t v = 0;
        if (!number(n, v, UINT32_MAX) || v < least) return wanted;
        to = uint32_t(v);
        return {};
    };
}
Reader addresses(std::set<uint64_t>& to) {
    return [&to](const toml::node& n, const toml::node*& where) -> std::string {
        const toml::array* const list = n.as_array();
        if (!list) return "a list of addresses";
        for (const toml::node& e : *list) {
            uint64_t v = 0;
            if (!number(e, v)) { where = &e; return kAddress; }
            to.insert(v);
        }
        return {};
    };
}
template <class E> Reader word(E& to, std::vector<std::pair<std::string_view, E>> words) {
    return [&to, words](const toml::node& n, const toml::node*&) -> std::string {
        if (n.is_string()) for (const auto& [w, value] : words) if (w == n.as_string()->get()) { to = value; return {}; }
        std::string wanted;
        for (const auto& [w, value] : words) wanted += (wanted.empty() ? "\"" : " or \"") + std::string(w) + "\"";
        return wanted;
    };
}
Reader file(std::filesystem::path& to, const std::filesystem::path& folder) {
    return [&to, folder](const toml::node& n, const toml::node*&) -> std::string {
        if (!n.is_string() || n.as_string()->get().empty()) return "a path, relative to the options";
        to = folder / n.as_string()->get();
        return {};
    };
}
// How many registers: true, false or a number.
Reader registers(uint32_t& to, uint32_t most) {
    return [&to, most](const toml::node& n, const toml::node*&) -> std::string {
        if (n.is_boolean()) { to = n.as_boolean()->get() ? Locals::kUsual : 0; return {}; }
        uint64_t v = 0;
        if (!number(n, v, most)) return "true, false, or how many registers: 0 to " + std::to_string(most);
        to = uint32_t(v);
        return {};
    };
}

// A table of [[function]], [[data]] or [[switch]]: exactly these keys.
std::string only(const toml::table& t, std::string_view first, std::string_view second, const toml::node*& where) {
    for (const auto& [key, value] : t) if (key.str() != first && key.str() != second) { where = &value; return std::string(first) + " and " + std::string(second) + ", and no " + std::string(key.str()); }
    return {};
}
Reader ranges(std::map<uint64_t, uint64_t>& to) {
    return [&to](const toml::node& n, const toml::node*& where) -> std::string {
        constexpr const char* kWanted = "tables of address and size";
        const toml::array* const list = n.as_array();
        if (!list) return kWanted;
        for (const toml::node& e : *list) {
            where = &e;
            const toml::table* const t = e.as_table();
            if (!t) return kWanted;
            if (const std::string wrong = only(*t, "address", "size", where); !wrong.empty()) return wrong;
            const toml::node *const address = t->get("address"), *const size = t->get("size");
            uint64_t a = 0, s = 0;
            if (!address || !size || !number(*address, a) || !number(*size, s)) return kWanted;
            to[a] = s;
        }
        return {};
    };
}
Reader switches(std::map<uint64_t, std::vector<uint64_t>>& to) {
    return [&to](const toml::node& n, const toml::node*& where) -> std::string {
        constexpr const char* kWanted = "tables of at and targets, a list of addresses";
        const toml::array* const list = n.as_array();
        if (!list) return kWanted;
        for (const toml::node& e : *list) {
            where = &e;
            const toml::table* const t = e.as_table();
            if (!t) return kWanted;
            if (const std::string wrong = only(*t, "at", "targets", where); !wrong.empty()) return wrong;
            const toml::node *const at = t->get("at"), *const targets = t->get("targets");
            uint64_t a = 0;
            if (!at || !number(*at, a) || !targets || !targets->is_array() || targets->as_array()->empty()) return kWanted;
            std::vector<uint64_t>& all = to[a];
            for (const toml::node& x : *targets->as_array()) {
                uint64_t v = 0;
                if (!number(x, v)) { where = &x; return kAddress; }
                all.push_back(v);
            }
        }
        return {};
    };
}

// The names of [cycles]: a32/passes/time.cpp says what they cost. Those of memory can have the top byte of its addresses behind them, as in thumb_s_08.
bool costs(std::string_view name) {
    const auto digit = [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'); };
    for (const std::string_view plain : {"internal", "multiply", "coprocessor", "io_ends_block", "all_flags"}) if (name == plain) return true;
    if (name.size() > 3 && name[name.size() - 3] == '_' && digit(name[name.size() - 2]) && digit(name.back())) name.remove_suffix(3);
    for (const std::string_view memory : {"arm_s", "arm_n", "thumb_s", "thumb_n", "word_s", "word_n", "half_n"}) if (name == memory) return true;
    return false;
}
Reader cycles(std::map<std::string, uint32_t>& to) {
    return [&to](const toml::node& n, const toml::node*& where) -> std::string {
        const toml::table* const t = n.as_table();
        if (!t) return "a table of costs";
        for (const auto& [key, value] : *t) {
            where = &value;
            uint64_t v = 0;
            if (!costs(key.str())) return "a table without " + std::string(key.str()) + ": nothing costs what is called so (arm_s arm_n thumb_s thumb_n word_s word_n half_n, each also with _08 for the memory at 0x08000000; internal multiply coprocessor io_ends_block all_flags)";
            if (value.is_boolean()) v = value.as_boolean()->get();
            else if (!number(value, v, UINT32_MAX)) return "a table of numbers, none of them negative";
            to[std::string(key.str())] = uint32_t(v);
        }
        return {};
    };
}

// How many letters have to change: for "did you mean".
size_t letters_apart(std::string_view a, std::string_view b) {
    std::vector<size_t> row(b.size() + 1);
    for (size_t j = 0; j <= b.size(); ++j) row[j] = j;
    for (size_t i = 0; i < a.size(); ++i) {
        size_t corner = row[0]++;
        for (size_t j = 0; j < b.size(); ++j) {
            const size_t replace = corner + (a[i] != b[j]);
            corner = row[j + 1];
            row[j + 1] = std::min({replace, corner + 1, row[j] + 1});
        }
    }
    return row[b.size()];
}

// One hexadecimal number at the start of a line, and anything behind a space; empty lines, and lines that begin with #.
bool read_entries(const std::filesystem::path& path, std::set<uint64_t>& to, std::string* error) {
    std::ifstream in(path);
    if (!in) { *error = "cannot read " + path.string(); return false; }
    std::string line;
    for (uint32_t n = 1; std::getline(in, line); ++n) {
        const size_t from = line.find_first_not_of(" \t\r");
        if (from == std::string::npos || line[from] == '#') continue;
        char* end = nullptr;
        const char* const start = line.c_str() + from;
        const uint64_t v = std::strtoull(start, &end, 16);
        const bool digits = (*start >= '0' && *start <= '9') || (*start >= 'a' && *start <= 'f') || (*start >= 'A' && *start <= 'F');
        if (!digits || end == start || (*end && *end != ' ' && *end != '\t' && *end != '\r')) {
            *error = path.string() + ":" + std::to_string(n) + ": a hexadecimal address is wanted at the start of the line";
            return false;
        }
        to.insert(v);
    }
    return true;
}
}  // namespace

bool read_options(const std::filesystem::path& path, Options& o, std::string* error) {
    const auto give = [&](uint32_t line, const std::string& what) {
        if (error) *error = path.string() + (line ? ":" + std::to_string(line) : std::string()) + ": " + what;
        return false;
    };
    std::error_code none;
    if (!std::filesystem::is_regular_file(path, none)) return give(0, "there is no such file");
    const toml::parse_result parsed = toml::parse_file(path.string());
    if (!parsed) return give(uint32_t(parsed.error().source().begin.line), std::string(parsed.error().description()));
    const std::filesystem::path folder = path.parent_path();

    const std::map<std::string, Reader, std::less<>> keys = {
        {"program", file(o.program, folder)}, {"out", file(o.out, folder)}, {"files", count(o.files, 0, "how many files, or 0 for one for every functions_per_file functions")},
        {"functions_per_file", count(o.functions_per_file, 1, "a number, 1 or more")}, {"comments", flag(o.comments)}, {"allow_problems", flag(o.allow_problems)},
        {"entries", addresses(o.entries)}, {"entries_file", file(o.entries_file, folder)}, {"function", ranges(o.functions)}, {"data", ranges(o.data)}, {"switch", switches(o.switches)},
        {"no_return", addresses(o.no_return)}, {"long_branches", addresses(o.long_branches)}, {"landing_points", addresses(o.landing_points)},
        {"landings", word<Landings>(o.landings, {{"none", Landings::None}, {"auto", Landings::Auto}, {"all", Landings::All}})},
        {"safe_points", word<SafePoints>(o.safe_points, {{"none", SafePoints::None}, {"loops", SafePoints::Loops}, {"blocks", SafePoints::Blocks}})},
        {"memory", word<bool>(o.flat_memory, {{"flat", true}, {"pages", false}})}, {"extents", flag(o.extents)}, {"check_returns", flag(o.check_returns)}, {"cycles", cycles(o.cycles)},
        {"registers_as_locals", registers(o.locals.general, 32)}, {"vectors_as_locals", registers(o.locals.vectors, 32)},
        {"calls_change", word<bool>(o.locals.convention, {{"all", false}, {"convention", true}})},
    };
    for (const auto& [key, node] : parsed.table()) {
        const uint32_t line = uint32_t(key.source().begin.line);
        const auto k = keys.find(key.str());
        if (k == keys.end()) {
            std::string closest;
            size_t best = 3;
            for (const auto& [name, reader] : keys) if (const size_t d = letters_apart(name, key.str()); d < best) { best = d; closest = name; }
            return give(line, "unknown option " + std::string(key.str()) + (closest.empty() ? std::string() : ". Is it " + closest + "?"));
        }
        const toml::node* where = nullptr;
        if (const std::string wanted = k->second(node, where); !wanted.empty()) {
            const uint32_t at = where && where->source().begin ? uint32_t(where->source().begin.line) : line;
            return give(at, "wrong kind of value for " + std::string(key.str()) + ": it has to be " + wanted);
        }
        o.given[std::string(key.str())] = line;
    }
    if (o.program.empty() || o.out.empty()) return give(0, "program and out are needed");
    if (o.given.count("functions_per_file") && o.files != 0) return give(o.given["functions_per_file"], "functions_per_file does nothing without files = 0");
    if (o.locals.convention && !o.locals.general && !o.locals.vectors) return give(o.given["calls_change"], "calls_change does nothing without registers_as_locals or vectors_as_locals");
    if (!o.entries_file.empty()) {
        std::string what;
        if (!read_entries(o.entries_file, o.entries, &what)) return give(o.given["entries_file"], what);
    }
    return true;
}

}  // namespace nue::legacy::arm::tool
