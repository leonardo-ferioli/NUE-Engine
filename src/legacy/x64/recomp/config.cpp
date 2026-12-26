// The command line and the TOML file (config.h).
#include "config.h"

#include <toml++/toml.hpp>

#include <cstdlib>
#include <cstring>

namespace nue::x64recomp {
namespace {

struct Wrong { std::string text; };                 // thrown and caught in this file

uint64_t number(const toml::node& n, const char* what) {
    const auto v = n.value<int64_t>();
    if (!v || *v < 0) throw Wrong{std::string(what) + ": a number is missing or negative"};
    return static_cast<uint64_t>(*v);
}
uint64_t number(const toml::table& t, const char* key, const char* what) {
    const toml::node* n = t.get(key);
    if (!n) throw Wrong{std::string(what) + ": `" + key + "` is missing"};
    return number(*n, what);
}
template <class Use> void each(const toml::table& file, const char* key, Use&& use) {
    const toml::node* n = file.get(key);
    if (!n) return;
    const toml::array* a = n->as_array();
    if (!a) throw Wrong{std::string("`") + key + "` must be a list"};
    for (const toml::node& item : *a) use(item);
}
void numbers(const toml::table& file, const char* key, std::vector<uint64_t>& out) { each(file, key, [&](const toml::node& n) { out.push_back(number(n, key)); }); }
void names(const toml::table& file, const char* key, std::vector<std::string>& out) {
    each(file, key, [&](const toml::node& n) { const auto s = n.value<std::string>(); if (!s) throw Wrong{std::string("`") + key + "` must hold names"}; out.push_back(*s); });
}
const toml::table& table_of(const toml::node& n, const char* key) {
    const toml::table* t = n.as_table();
    if (!t) throw Wrong{std::string("`") + key + "` must hold tables"};
    return *t;
}
void flag(const toml::table& file, const char* key, bool& out) {
    if (const toml::node* n = file.get(key)) { const auto v = n->value<bool>(); if (!v) throw Wrong{std::string("`") + key + "` must be true or false"}; out = *v; }
}

bool abi_named(const std::string& name, Abi& out) {
    if (name == "win64") out = Abi::Win64; else if (name == "sysv") out = Abi::SysV; else return false;
    return true;
}

void read(const toml::table& file, Config& out) {
    static constexpr const char* kKeys[] = {"abi", "functions", "no_return", "no_return_names", "jump_tables", "resume_points", "setjmp_names", "host_functions", "plain_memory",
                                            "flags_cross_calls", "flags_dead_at_calls", "chunk_bytes", "emit_analysis_path", "registers_in_locals", "exact_estimates", "comments", "allow_unresolved", "raw"};
    for (auto&& [key, value] : file) {
        bool known = false;
        for (const char* k : kKeys) known = known || key.str() == k;
        if (!known) throw Wrong{"`" + std::string(key.str()) + "` is not a key of this file"};       // a misspelt one would be ignored without a word
    }
    each(file, "functions", [&](const toml::node& n) {
        if (n.is_integer()) { out.functions.push_back({number(n, "functions"), 0}); return; }
        const toml::table& t = table_of(n, "functions");
        const uint64_t begin = number(t, "address", "functions"), size = t.get("size") ? number(t, "size", "functions") : 0;
        out.functions.push_back({begin, size ? begin + size : 0});
    });
    each(file, "jump_tables", [&](const toml::node& n) {
        const toml::table& t = table_of(n, "jump_tables");
        ManualJumpTable m;
        m.jump = number(t, "jump", "jump_tables");
        m.table = number(t, "table", "jump_tables");
        m.count = static_cast<uint32_t>(number(t, "count", "jump_tables"));
        if (const auto kind = t["kind"].value<std::string>()) m.kind = *kind;
        if (m.kind != "relative" && m.kind != "image" && m.kind != "absolute") throw Wrong{"jump_tables: `kind` is relative, image or absolute"};
        m.entry_bytes = m.kind == "absolute" ? 8 : 4;
        out.jump_tables.push_back(std::move(m));
    });
    each(file, "host_functions", [&](const toml::node& n) {
        const toml::table& t = table_of(n, "host_functions");
        const auto symbol = t["symbol"].value<std::string>();
        if (!symbol) throw Wrong{"host_functions: `symbol` is missing"};
        out.host_functions[number(t, "address", "host_functions")] = *symbol;
    });
    numbers(file, "no_return", out.no_return);
    numbers(file, "resume_points", out.resume_points);
    numbers(file, "plain_memory", out.plain_memory);
    numbers(file, "flags_cross_calls", out.flags_cross_calls);
    names(file, "no_return_names", out.no_return_names);
    names(file, "setjmp_names", out.setjmp_names);
    flag(file, "flags_dead_at_calls", out.flags_dead_at_calls);
    flag(file, "registers_in_locals", out.registers_in_locals);
    flag(file, "exact_estimates", out.exact_estimates);
    flag(file, "comments", out.comments);
    flag(file, "allow_unresolved", out.allow_unresolved);
    flag(file, "raw", out.raw);
    if (const toml::node* n = file.get("chunk_bytes")) out.chunk_bytes = number(*n, "chunk_bytes");
    if (out.chunk_bytes == 0) throw Wrong{"`chunk_bytes` must be more than 0"};
    if (const auto path = file["emit_analysis_path"].value<std::string>()) out.emit_analysis_path = *path;
    if (const auto abi = file["abi"].value<std::string>()) {
        if (!abi_named(*abi, out.abi)) throw Wrong{"`abi` is win64 or sysv"};
        out.abi_given = true;
    }
}

}  // namespace

const char* usage() {
    return "nue_x64_recomp <image> --name <name> --out <folder> [--config file.toml] [--abi win64|sysv] [--jobs N] [--allow-unresolved] [--raw] [--fast]\n"
           "  Translates an x86-64 executable (PE, PlayStation 4 ELF) to C++. src/legacy/x64/README.md has the keys of the configuration.\n";
}

bool read_config_file(const std::string& path, Config& out, std::string& error) {
    try {
        read(toml::parse_file(path), out);
        return true;
    } catch (const Wrong& e) { error = path + ": " + e.text; }
    catch (const toml::parse_error& e) { error = path + ": line " + std::to_string(e.source().begin.line) + ": " + std::string(e.description()); }
    return false;
}

bool parse_command_line(int argc, char** argv, Config& out, std::string& error) {
    // the file first, so that the command line wins over it
    for (int i = 1; i + 1 < argc; ++i)
        if (std::strcmp(argv[i], "--config") == 0) { out.config_path = argv[i + 1]; if (!read_config_file(out.config_path, out, error)) return false; }
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        const auto value = [&](std::string& to) { if (i + 1 >= argc) { error = a + " needs a value"; return false; } to = argv[++i]; return true; };
        std::string text;
        if (a == "--name") { if (!value(out.name)) return false; }
        else if (a == "--out") { if (!value(out.out_dir)) return false; }
        else if (a == "--config") { if (!value(text)) return false; }
        else if (a == "--abi") { if (!value(text)) return false; if (!abi_named(text, out.abi)) { error = "--abi is win64 or sysv"; return false; } out.abi_given = true; }
        else if (a == "--jobs") { if (!value(text)) return false; out.jobs = static_cast<unsigned>(std::strtoul(text.c_str(), nullptr, 10)); }
        else if (a == "--allow-unresolved") out.allow_unresolved = true;
        else if (a == "--raw") out.raw = true;
        else if (a == "--fast") out.registers_in_locals = true;
        else if (!a.empty() && a[0] == '-') { error = "unknown option " + a; return false; }
        else if (out.image_path.empty()) out.image_path = a;
        else { error = "more than one image: " + a; return false; }
    }
    if (out.image_path.empty() || out.name.empty() || out.out_dir.empty()) { error = argc > 1 ? "the image, --name and --out are needed" : ""; return false; }
    const auto letter = [](char ch) { return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || ch == '_'; };
    for (size_t i = 0; i < out.name.size(); ++i)
        if (!letter(out.name[i]) && (i == 0 || out.name[i] < '0' || out.name[i] > '9')) { error = "--name must be a C++ identifier"; return false; }
    if (out.jobs == 0) out.jobs = 1;
    return true;
}

}  // namespace nue::x64recomp
