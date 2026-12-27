// The configuration, TOML. Paths are relative to its file. README.md has the list of keys.
#include "recomp/unit.hpp"

#include <toml++/toml.hpp>

namespace nue::legacy::x86::tool {
namespace {
using Ranges = std::vector<std::pair<uint32_t, uint32_t>>;

uint32_t number(const toml::table& t, const char* key, uint32_t otherwise) { return uint32_t(t[key].value_or<int64_t>(otherwise)); }
bool flag(const toml::table& t, const char* key, bool otherwise) { return t[key].value_or<bool>(bool(otherwise)); }
void read_set(const toml::table& t, const char* key, std::set<uint32_t>& out) {
    if (const toml::array* a = t[key].as_array()) for (const toml::node& n : *a) if (const auto v = n.value<int64_t>()) out.insert(uint32_t(*v));
}
void read_ranges(const toml::table& t, const char* key, Ranges& out) {
    const toml::array* a = t[key].as_array();
    if (!a) return;
    for (const toml::node& n : *a)
        if (const toml::array* pair = n.as_array(); pair && pair->size() == 2) out.emplace_back(uint32_t(pair->get(0)->value_or<int64_t>(0)), uint32_t(pair->get(1)->value_or<int64_t>(0)));
}

// Adds what a file says to what the files before it said: lists grow, and a value, a function or a jump table is the last one's.
bool read_file(const std::filesystem::path& path, Options& o, std::string* error, int depth) {
    const auto fail = [&](const std::string& what) { if (error) *error = path.string() + ": " + what; return false; };
    toml::table root;
    try {
        root = toml::parse_file(path.string());
    } catch (const toml::parse_error& e) {
        return fail(std::string(e.description()) + " (line " + std::to_string(e.source().begin.line) + ")");
    }
    const std::filesystem::path folder = path.parent_path();
    const auto file = [&](const toml::table& t, const char* key, std::filesystem::path& out) {
        const std::string s = t[key].value_or(std::string());
        if (!s.empty()) out = folder / s;
    };
    static const toml::table kNone;
    const auto section = [&](const char* name) -> const toml::table& { const toml::table* t = root[name].as_table(); return t ? *t : kNone; };

    const toml::table& main = section("main");
    if (const toml::array* a = main["include"].as_array())
        for (const toml::node& n : *a) {
            const std::string s = n.value_or(std::string());
            if (s.empty() || depth > 8) return fail("[main] include is a list of files, and none includes itself");
            if (!read_file(folder / s, o, error, depth + 1)) return false;
        }
    file(main, "program", o.program);
    file(main, "out", o.out);
    file(main, "report", o.report);
    file(main, "seen", o.seen);
    o.files = number(main, "files", o.files);
    if (o.files == 0) o.files = 1;
    o.comments = flag(main, "comments", o.comments);
    o.allow_unresolved = flag(main, "allow_unresolved", o.allow_unresolved);

    const toml::table& memory = section("memory");
    o.high = number(memory, "high", o.high);
    o.alias = number(memory, "alias", o.alias);
    o.alias_size = number(memory, "alias_size", o.alias_size);
    o.alias_to = number(memory, "alias_to", o.alias_to);
    read_ranges(memory, "no_hardware", o.no_hardware);

    const toml::table& analysis = section("analysis");
    o.pointers = flag(analysis, "pointers", o.pointers);
    o.gaps = flag(analysis, "gaps", o.gaps);
    read_ranges(analysis, "data", o.data);
    read_set(analysis, "host_functions", o.host_functions);
    read_set(analysis, "no_return", o.no_return);
    read_set(analysis, "resume", o.resume);
    read_set(analysis, "setjmp", o.setjmp_functions);

    const toml::table& speed = section("speed");
    o.live_flags = flag(speed, "live_flags", o.live_flags);
    o.registers_as_locals = flag(speed, "registers_as_locals", o.registers_as_locals);

    // [[function]] address, size, found       [[jump_table]] at, targets, bytes, bounded       [[x87]] address, entry, exit
    if (const toml::array* a = root["function"].as_array())
        for (const toml::node& n : *a) {
            const toml::table* t = n.as_table();
            if (!t) continue;
            const uint32_t address = number(*t, "address", 0);
            o.functions[address] = number(*t, "size", 0);
            o.found.erase(address);
            if (const std::string why = (*t)["found"].value_or(std::string()); !why.empty()) {
                Start start;
                if (!start_from(why, start)) return fail("a [[function]] is found = \"" + why + "\", which is no reason");
                o.found[address] = start;
            }
        }
    if (const toml::array* a = root["jump_table"].as_array())
        for (const toml::node& n : *a)
            if (const toml::table* t = n.as_table()) {
                JumpTable j;
                j.at = number(*t, "at", 0);
                if (const toml::array* targets = (*t)["targets"].as_array()) for (const toml::node& v : *targets) j.targets.push_back(uint32_t(v.value_or<int64_t>(0)));
                read_ranges(*t, "bytes", j.bytes);
                j.bounded = flag(*t, "bounded", true);
                o.jump_tables[j.at] = std::move(j);
            }
    if (const toml::array* a = root["x87"].as_array())
        for (const toml::node& n : *a)
            if (const toml::table* t = n.as_table()) o.x87_depth[number(*t, "address", 0)] = {int((*t)["entry"].value_or<int64_t>(0)), int((*t)["exit"].value_or<int64_t>(0))};
    return true;
}
}  // namespace

bool read_options(const std::filesystem::path& path, Options& o, std::string* error) {
    if (!read_file(path, o, error, 0)) return false;
    if (!o.program.empty() && !o.out.empty()) return true;
    if (error) *error = path.string() + ": [main] needs program and out";
    return false;
}

}  // namespace nue::legacy::x86::tool
