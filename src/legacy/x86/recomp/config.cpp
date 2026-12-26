// The configuration, TOML. Paths are relative to its file. README.md has the list of keys.
#include "recomp/unit.hpp"

#include <toml++/toml.hpp>

namespace nue::legacy::x86::tool {
namespace {
using Ranges = std::vector<std::pair<uint32_t, uint32_t>>;

void read_set(const toml::table& t, const char* key, std::set<uint32_t>& out) {
    if (const toml::array* a = t[key].as_array()) for (const toml::node& n : *a) if (const auto v = n.value<int64_t>()) out.insert(uint32_t(*v));
}
void read_ranges(const toml::table& t, const char* key, Ranges& out) {
    const toml::array* a = t[key].as_array();
    if (!a) return;
    for (const toml::node& n : *a)
        if (const toml::array* pair = n.as_array(); pair && pair->size() == 2) out.emplace_back(uint32_t(pair->get(0)->value_or<int64_t>(0)), uint32_t(pair->get(1)->value_or<int64_t>(0)));
}
}  // namespace

bool read_options(const std::filesystem::path& path, Options& o, std::string* error) {
    toml::table root;
    try {
        root = toml::parse_file(path.string());
    } catch (const toml::parse_error& e) {
        if (error) *error = path.string() + ": " + std::string(e.description()) + " (line " + std::to_string(e.source().begin.line) + ")";
        return false;
    }
    const std::filesystem::path folder = path.parent_path();
    const auto file = [&](const toml::table& t, const char* key) {
        const std::string s = t[key].value_or(std::string());
        return s.empty() ? std::filesystem::path() : folder / s;
    };
    static const toml::table kNone;
    const auto section = [&](const char* name) -> const toml::table& { const toml::table* t = root[name].as_table(); return t ? *t : kNone; };

    const toml::table& main = section("main");
    o.program = file(main, "program");
    o.out = file(main, "out");
    if (o.program.empty() || o.out.empty()) { if (error) *error = path.string() + ": [main] needs program and out"; return false; }
    o.files = uint32_t(main["files"].value_or<int64_t>(1));
    if (o.files == 0) o.files = 1;
    o.comments = main["comments"].value_or(false);
    o.allow_unresolved = main["allow_unresolved"].value_or(false);
    o.report = file(main, "report");
    o.seen = file(main, "seen");

    const toml::table& memory = section("memory");
    o.high = uint32_t(memory["high"].value_or<int64_t>(0));
    o.alias = uint32_t(memory["alias"].value_or<int64_t>(0));
    o.alias_size = uint32_t(memory["alias_size"].value_or<int64_t>(0));
    o.alias_to = uint32_t(memory["alias_to"].value_or<int64_t>(0));
    read_ranges(memory, "no_hardware", o.no_hardware);

    const toml::table& analysis = section("analysis");
    o.pointers = analysis["pointers"].value_or(true);
    o.gaps = analysis["gaps"].value_or(true);
    read_ranges(analysis, "data", o.data);
    read_set(analysis, "host_functions", o.host_functions);
    read_set(analysis, "no_return", o.no_return);
    read_set(analysis, "resume", o.resume);
    read_set(analysis, "setjmp", o.setjmp_functions);

    const toml::table& speed = section("speed");
    o.live_flags = speed["live_flags"].value_or(true);
    o.registers_as_locals = speed["registers_as_locals"].value_or(false);

    // [[function]] address, size       [[jump_table]] at, targets       [[x87]] address, entry, exit
    if (const toml::array* a = root["function"].as_array())
        for (const toml::node& n : *a) if (const toml::table* t = n.as_table()) o.functions[uint32_t((*t)["address"].value_or<int64_t>(0))] = uint32_t((*t)["size"].value_or<int64_t>(0));
    if (const toml::array* a = root["jump_table"].as_array())
        for (const toml::node& n : *a)
            if (const toml::table* t = n.as_table()) {
                JumpTable j;
                j.at = uint32_t((*t)["at"].value_or<int64_t>(0));
                if (const toml::array* targets = (*t)["targets"].as_array()) for (const toml::node& v : *targets) j.targets.push_back(uint32_t(v.value_or<int64_t>(0)));
                o.jump_tables[j.at] = std::move(j);
            }
    if (const toml::array* a = root["x87"].as_array())
        for (const toml::node& n : *a)
            if (const toml::table* t = n.as_table()) o.x87_depth[uint32_t((*t)["address"].value_or<int64_t>(0))] = {int((*t)["entry"].value_or<int64_t>(0)), int((*t)["exit"].value_or<int64_t>(0))};
    return true;
}

}  // namespace nue::legacy::x86::tool
