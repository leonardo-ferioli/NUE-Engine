// Reads the configuration (config.hpp).
#include "config/config.hpp"

#define TOML_EXCEPTIONS 0
#include <toml++/toml.hpp>

#include <algorithm>
#include <filesystem>
#include <sstream>

namespace nue::legacy::ps2::vu_recomp {

namespace {

using View = toml::node_view<const toml::node>;

std::vector<uint32_t> numbers_of(const View& v) {
    std::vector<uint32_t> out;
    if (const toml::array* a = v.as_array()) for (const toml::node& n : *a) out.push_back(uint32_t(n.value_or<int64_t>(0)));
    return out;
}
unsigned count_of(const View& v, unsigned otherwise) { return unsigned(std::clamp<int64_t>(v.value_or<int64_t>(otherwise), 1, 1 << 30)); }

bool is_name(const std::string& s) {
    const auto letter = [](char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; };
    return !s.empty() && letter(s[0]) && std::all_of(s.begin(), s.end(), [&](char c) { return letter(c) || (c >= '0' && c <= '9'); });
}

}  // namespace

bool read_config(const std::string& path, Config& out, std::string& error) {
    const toml::parse_result parsed = toml::parse_file(path);
    if (!parsed) {
        std::ostringstream text;
        text << parsed.error();
        error = "cannot read the configuration " + path + ": " + text.str();
        return false;
    }
    const toml::table& root = parsed.table();
    const std::filesystem::path folder = std::filesystem::path(path).parent_path();
    const auto place = [&](const std::string& v) { return (folder / v).lexically_normal().generic_string(); };
    const View main = root["main"];

    Config c;
    c.name = main["name"].value_or<std::string>("vu");
    c.options.prefix = main["prefix"].value_or<std::string>(c.name + "_");
    c.output = place(main["output"].value_or<std::string>("generated"));
    c.files = count_of(main["files"], 1);
    c.options.states = count_of(main["states"], c.options.states);
    c.options.waits = count_of(main["waits"], c.options.waits);
    c.options.nodes = count_of(main["nodes"], c.options.nodes);
    if (const toml::array* a = main["programs"].as_array()) {
        for (const toml::node& n : *a) if (const auto v = n.value<std::string>()) c.programs.push_back(place(*v));
    } else if (const auto v = main["programs"].value<std::string>()) {
        c.programs.push_back(place(*v));
    }
    if (const toml::array* a = root["scan"].as_array()) for (const toml::node& n : *a) {
        const View v(n);
        ScanFile s;
        const std::string file = v["file"].value_or<std::string>(""), save = v["save"].value_or<std::string>("");
        if (file.empty()) { error = path + ": a [[scan]] needs a `file`"; return false; }
        s.file = place(file);
        if (!save.empty()) s.save = place(save);
        s.options.unit = v["unit"].value_or<int64_t>(1) ? 1 : 0;
        s.options.starts = numbers_of(v["starts"]);
        s.options.find_starts = v["find_starts"].value_or(true);
        c.scans.push_back(std::move(s));
    }
    if (const toml::array* a = root["program"].as_array()) for (const toml::node& n : *a) {
        const View v(n);
        ProgramNote p;
        p.name = v["name"].value_or<std::string>("");
        if (p.name.empty()) { error = path + ": a [[program]] needs a `name`"; return false; }
        p.targets = numbers_of(v["targets"]);
        p.skip = v["skip"].value_or(false);
        c.notes.push_back(std::move(p));
    }
    if (!is_name(c.name) || !is_name(c.options.prefix + "x")) { error = path + ": `name` and `prefix` are parts of names in C++: letters, digits and _, and no digit first"; return false; }
    if (c.programs.empty() && c.scans.empty()) { error = path + ": [main] needs `programs`, a folder, or there must be a [[scan]]"; return false; }
    out = std::move(c);
    return true;
}

}  // namespace nue::legacy::ps2::vu_recomp
