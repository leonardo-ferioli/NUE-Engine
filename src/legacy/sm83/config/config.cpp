#include "config/config.hpp"

#include "nue_legacy/sm83/program.hpp"

#define TOML_EXCEPTIONS 0
#include <toml++/toml.hpp>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <iterator>
#include <optional>
#include <sstream>
#include <string_view>

namespace nue::legacy::sm83::recomp {
namespace {

// Takes values out of the file and keeps the first thing that is wrong with it.
class Reader {
public:
    explicit Reader(const std::string& path) : path_(path) {}
    const std::string& error() const { return error_; }
    void fail(const std::string& text) { if (error_.empty()) error_ = path_ + ": " + text; }

    void keys(const toml::table& t, const std::string& where, std::initializer_list<std::string_view> known) {
        for (const auto& [key, value] : t) if (std::find(known.begin(), known.end(), key.str()) == known.end()) fail("unknown key `" + std::string(key.str()) + "` in " + where);
    }
    // Without `otherwise` the key has to be there.
    int64_t number(const toml::table& t, const std::string& where, const char* key, int64_t low, int64_t high, std::optional<int64_t> otherwise = {}) {
        const toml::node* n = t.get(key);
        if (!n) {
            if (!otherwise) fail(where + " needs `" + key + "`");
            return otherwise.value_or(low);
        }
        const std::optional<int64_t> v = n->value<int64_t>();
        if (v && *v >= low && *v <= high) return *v;
        char text[80];
        std::snprintf(text, sizeof text, "` is not a number from 0x%llX to 0x%llX", static_cast<unsigned long long>(low < 0 ? 0 : low), static_cast<unsigned long long>(high));
        fail("in " + where + " `" + key + text);
        return low;
    }
    std::string text(const toml::table& t, const std::string& where, const char* key, const char* otherwise = "") {
        const toml::node* n = t.get(key);
        if (!n) return otherwise;
        const std::optional<std::string> v = n->value<std::string>();
        if (!v) fail("in " + where + " `" + key + "` is not a text");
        return v.value_or("");
    }
    // Bank 0 is at 0000 unless something else is said. At 4000 no bank goes without saying.
    Location location(const toml::table& t, const std::string& where) {
        const uint16_t address = uint16_t(number(t, where, "address", 0, 0x7FFF));
        const std::optional<int64_t> usual = address < 0x4000 ? std::optional<int64_t>(0) : std::nullopt;
        const Location l = at(uint16_t(number(t, where, "bank", 0, kBanks - 1, usual)), address);
        if (number(t, where, "window", 0, 1, l.window) != l.window) fail("in " + where + " `window` is not where the address is");
        return l;
    }
    // Every [[name]] of the file.
    template <class F> void each(const toml::table& root, const char* name, F&& f) {
        const toml::node* n = root.get(name);
        if (!n) return;
        const std::string where = "[[" + std::string(name) + "]]";
        const toml::array* list = n->as_array();
        if (!list) { fail("write " + where + " with two brackets on each side"); return; }
        for (const toml::node& e : *list) {
            if (const toml::table* t = e.as_table()) f(*t, where);
            else fail(where + " is not a table");
        }
    }

private:
    std::string path_, error_;
};

bool identifier(const std::string& s) {
    if (s.empty() || std::isdigit(static_cast<unsigned char>(s[0]))) return false;
    return std::all_of(s.begin(), s.end(), [](char c) { return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_'; });
}

std::string hash_text(const std::vector<uint8_t>& bytes) {
    char hash[24];
    std::snprintf(hash, sizeof hash, "%016llx", static_cast<unsigned long long>(rom_hash(bytes.data(), bytes.size())));
    return hash;
}

bool read_rom(Config& c, std::string* error) {
    std::ifstream f(c.rom_path, std::ios::binary);
    if (!f) { *error = "unable to load the ROM: cannot open " + c.rom_path; return false; }
    c.rom.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    if (c.rom.size() < 0x150) { *error = c.rom_path + " is too short for a cartridge"; return false; }
    if (c.rom.size() > size_t(kBanks) * 0x4000) { *error = c.rom_path + " is larger than any cartridge"; return false; }
    const std::string hash = hash_text(c.rom);
    size_t size = 0x8000;
    while (size < c.rom.size()) size *= 2;
    c.rom.resize(size, 0xFF);
    if (!c.rom_hash.empty() && c.rom_hash != hash && c.rom_hash != hash_text(c.rom)) {          // the second one is what the report shows of a file that was cut short
        *error = c.rom_path + " is not the ROM that the configuration is for (" + hash + ")";
        return false;
    }
    return true;
}

void read_ram_code(Reader& r, const toml::table& t, const std::string& where, Config& c) {
    r.keys(t, where, {"address", "size", "rom_bank", "rom_address", "changes", "wram_bank"});
    RamCode code;
    code.address = uint16_t(r.number(t, where, "address", 0x8000, 0xFFFF));
    code.wram_bank = uint16_t(r.number(t, where, "wram_bank", 0, 7, 0));
    const size_t size = size_t(r.number(t, where, "size", 1, 0x10000 - code.address));
    const uint16_t rom_address = uint16_t(r.number(t, where, "rom_address", 0, 0x7FFF));
    const std::optional<int64_t> usual = rom_address < 0x4000 ? std::optional<int64_t>(0) : std::nullopt;
    const size_t from = at(uint16_t(r.number(t, where, "rom_bank", 0, kBanks - 1, usual)), rom_address).offset();
    if (from + size > c.rom.size()) { r.fail("a " + where + " outside of the ROM"); return; }
    code.bytes.assign(c.rom.begin() + std::ptrdiff_t(from), c.rom.begin() + std::ptrdiff_t(from + size));
    if (const toml::node* n = t.get("changes")) {
        const toml::array* list = n->as_array();
        if (!list) { r.fail("in " + where + " `changes` is not a list"); return; }
        for (const toml::node& e : *list) {
            const std::optional<int64_t> v = e.value<int64_t>();
            if (!v || *v < 0 || size_t(*v) >= size) { r.fail("in " + where + " `changes` names a byte outside of the block"); return; }
            code.changes.insert(uint16_t(*v));
        }
    }
    c.ram_code.push_back(std::move(code));
}

}  // namespace

bool read_config(const std::string& path, Config* out, std::string* error) {
    toml::parse_result parsed = toml::parse_file(path);
    if (!parsed) {
        std::ostringstream text;
        text << parsed.error();
        *error = "cannot read the configuration " + path + ": " + text.str();
        return false;
    }
    const toml::table& root = parsed.table();
    const std::filesystem::path folder = std::filesystem::path(path).parent_path();
    const auto file = [&](const std::string& v) { return v.empty() ? v : (folder / v).lexically_normal().generic_string(); };
    Reader r(path);
    r.keys(root, "the file", {"main", "entry", "data", "jump_table", "inline_arguments", "ram_code", "hook"});
    const toml::table none;
    const toml::table& main = root["main"].is_table() ? *root["main"].as_table() : none;
    r.keys(main, "[main]", {"rom", "rom_hash", "output", "name", "prefix", "symbols", "traces", "analysis", "allow_unresolved"});

    Config c;
    c.rom_path = file(r.text(main, "[main]", "rom"));
    c.rom_hash = r.text(main, "[main]", "rom_hash");
    c.output = file(r.text(main, "[main]", "output", "generated"));
    c.name = r.text(main, "[main]", "name", "game");
    c.prefix = r.text(main, "[main]", "prefix");
    c.symbols = file(r.text(main, "[main]", "symbols"));
    c.analysis = file(r.text(main, "[main]", "analysis"));
    c.allow_unresolved = main["allow_unresolved"].value_or(false);
    if (main.contains("allow_unresolved") && !main["allow_unresolved"].is_boolean()) r.fail("`allow_unresolved` in [main] is true or false");
    if (const toml::array* a = main["traces"].as_array()) for (const toml::node& n : *a) c.traces.push_back(file(n.value_or<std::string>("")));
    if (c.rom_path.empty()) r.fail("[main] names no `rom`");
    if (c.name.empty() || c.name.find_first_of("/\\:*?\"<>|") != std::string::npos) r.fail("`name` in [main] is the beginning of the names of files");
    if (!c.prefix.empty() && !identifier(c.prefix)) r.fail("`prefix` in [main] is the beginning of a name in C++");
    if (!r.error().empty()) { *error = r.error(); return false; }
    if (!read_rom(c, error)) return false;

    r.each(root, "entry", [&](const toml::table& t, const std::string& where) {
        r.keys(t, where, {"bank", "address", "window", "name"});
        c.entries.push_back({r.location(t, where), r.text(t, where, "name")});
    });
    r.each(root, "data", [&](const toml::table& t, const std::string& where) {
        r.keys(t, where, {"bank", "address", "window", "size"});
        const Location l = r.location(t, where);
        c.data.push_back({l, uint32_t(r.number(t, where, "size", 1, 0x4000 - (l.address & 0x3FFF)))});
    });
    r.each(root, "jump_table", [&](const toml::table& t, const std::string& where) {
        r.keys(t, where, {"bank", "address", "window", "entries", "target_bank"});
        const Location l = r.location(t, where);
        const unsigned entries = unsigned(r.number(t, where, "entries", 1, 0x2000));
        c.tables.push_back({l, entries, t.contains("target_bank") ? int(r.number(t, where, "target_bank", 0, kBanks - 1)) : -1});
    });
    r.each(root, "inline_arguments", [&](const toml::table& t, const std::string& where) {
        r.keys(t, where, {"bank", "address", "window", "bytes"});
        c.inline_arguments.push_back({r.location(t, where), unsigned(r.number(t, where, "bytes", 1, 0x3FFF))});
    });
    r.each(root, "hook", [&](const toml::table& t, const std::string& where) {
        r.keys(t, where, {"bank", "address", "window", "function"});
        const Hook h{r.location(t, where), r.text(t, where, "function")};
        if (!identifier(h.function)) r.fail("`function` in " + where + " is the name of a function in C++");
        for (const Hook& other : c.hooks) if (other.where == h.where) r.fail("two " + where + " at one address: " + other.function + " and " + h.function);
        c.hooks.push_back(h);
    });
    r.each(root, "ram_code", [&](const toml::table& t, const std::string& where) { read_ram_code(r, t, where, c); });

    if (!c.symbols.empty() && !read_symbols(c.symbols, &c.entries)) r.fail("cannot open " + c.symbols);
    // The place of config/traces.cpp (package sm83-traces), which turns `traces` into entries and ram_code. Until it is there a file that names one is refused: what it asks for would not happen.
    if (!c.traces.empty()) r.fail("`traces` cannot be read by this version of the tool");
    if (!r.error().empty()) { *error = r.error(); return false; }
    *out = std::move(c);
    return true;
}

}  // namespace nue::legacy::sm83::recomp
