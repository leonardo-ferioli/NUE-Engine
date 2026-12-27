#include "config/config.hpp"

#include "nue_legacy/sm83/program.hpp"

#define TOML_EXCEPTIONS 0
#include <toml++/toml.hpp>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace nue::legacy::sm83::recomp {

using View = toml::node_view<const toml::node>;
static uint32_t number(const View& n) { return uint32_t(n.value_or<int64_t>(0)); }

static Location location(const View& v) {
    Location l = at(uint16_t(number(v["bank"])), uint16_t(number(v["address"])));
    l.window = uint8_t(v["window"].value_or<int64_t>(l.window));
    return l;
}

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
    const auto main = root["main"];
    Config c;
    c.rom_path = file(main["rom"].value_or<std::string>(""));
    c.rom_hash = main["rom_hash"].value_or<std::string>("");
    c.output = file(main["output"].value_or<std::string>("generated"));
    c.name = main["name"].value_or<std::string>("game");
    c.prefix = main["prefix"].value_or<std::string>("");
    c.symbols = file(main["symbols"].value_or<std::string>(""));
    c.analysis = file(main["analysis"].value_or<std::string>(""));
    c.allow_unresolved = main["allow_unresolved"].value_or(false);
    if (const toml::array* a = main["traces"].as_array()) for (const toml::node& n : *a) c.traces.push_back(file(n.value_or<std::string>("")));
    if (c.rom_path.empty()) { *error = path + ": [main] names no `rom`"; return false; }

    std::ifstream rom(c.rom_path, std::ios::binary);
    if (!rom) { *error = "unable to load the ROM: cannot open " + c.rom_path; return false; }
    c.rom.assign(std::istreambuf_iterator<char>(rom), std::istreambuf_iterator<char>());
    if (c.rom.size() < 0x150) { *error = c.rom_path + " is too short for a cartridge"; return false; }
    char hash[24];
    std::snprintf(hash, sizeof hash, "%016llx", static_cast<unsigned long long>(rom_hash(c.rom.data(), c.rom.size())));
    if (!c.rom_hash.empty() && c.rom_hash != hash) { *error = c.rom_path + " is not the ROM that the configuration is for (" + hash + ")"; return false; }
    size_t size = 0x8000;
    while (size < c.rom.size()) size *= 2;
    c.rom.resize(size, 0xFF);

    const auto each = [&](const char* name, auto&& f) { if (const toml::array* a = root[name].as_array()) for (const toml::node& n : *a) f(View(n)); };
    each("entry", [&](const View& v) { c.entries.push_back({location(v), v["name"].value_or<std::string>("")}); });
    each("data", [&](const View& v) { c.data.push_back({location(v), number(v["size"])}); });
    each("jump_table", [&](const View& v) { c.tables.push_back({location(v), number(v["entries"]), int(v["target_bank"].value_or<int64_t>(-1))}); });
    each("inline_arguments", [&](const View& v) { c.inline_arguments.push_back({location(v), number(v["bytes"])}); });
    each("hook", [&](const View& v) { c.hooks.push_back({location(v), v["function"].value_or<std::string>("")}); });
    bool good = true;
    each("ram_code", [&](const View& v) {
        RamCode r;
        r.address = uint16_t(number(v["address"]));
        r.wram_bank = uint16_t(number(v["wram_bank"]));
        const size_t from = at(uint16_t(number(v["rom_bank"])), uint16_t(number(v["rom_address"]))).offset(), count = number(v["size"]);
        if (from + count > c.rom.size()) { good = false; return; }
        r.bytes.assign(c.rom.begin() + std::ptrdiff_t(from), c.rom.begin() + std::ptrdiff_t(from + count));
        if (const toml::array* a = v["changes"].as_array()) for (const toml::node& n : *a) r.changes.insert(uint16_t(n.value_or<int64_t>(0)));
        c.ram_code.push_back(std::move(r));
    });
    if (!good) { *error = path + ": a [[ram_code]] outside of the ROM"; return false; }

    if (!c.symbols.empty()) {
        std::ifstream f(c.symbols);
        if (!f) { *error = "cannot open " + c.symbols; return false; }
        std::string line;
        while (std::getline(f, line)) {
            unsigned bank = 0, address = 0;
            char name[200] = "";
            if (std::sscanf(line.c_str(), "%x:%x %199s", &bank, &address, name) == 3 && address < 0x8000) c.entries.push_back({at(uint16_t(bank), uint16_t(address)), name});
        }
    }
    // Traces are read by the package that writes them (trace.hpp).
    *out = std::move(c);
    return true;
}

}  // namespace nue::legacy::sm83::recomp
