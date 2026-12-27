#include "config/config.hpp"
#include "nue_legacy/sh/module.hpp"

#define TOML_EXCEPTIONS 0
#include <toml++/toml.hpp>

#include <algorithm>
#include <cstdlib>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace nue::legacy::sh::recomp {

const SectionConfig* Config::section(const std::string& wanted) const {
    for (const SectionConfig& s : sections) if (s.name == wanted) return &s;
    return nullptr;
}

using View = toml::node_view<const toml::node>;
static uint32_t number(const View& n) { return uint32_t(n.value_or<int64_t>(0)); }
static std::vector<ProgramRange> ranges(const View& v) {
    std::vector<ProgramRange> out;
    if (const toml::array* a = v.as_array()) for (const toml::node& n : *a) out.push_back({number(View(n)["address"]), number(View(n)["size"])});
    return out;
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
    c.program = file(main["program"].value_or<std::string>(""));
    c.output = file(main["output"].value_or<std::string>("generated"));
    c.analysis = file(main["analysis"].value_or<std::string>(""));
    c.seeds = file(main["seeds"].value_or<std::string>(""));
    c.name = main["name"].value_or<std::string>("game");
    c.prefix = main["prefix"].value_or<std::string>("");
    c.runtime_header = main["runtime_header"].value_or<std::string>("");
    c.entry = uint32_t(main["entry"].value_or<int64_t>(0));
    c.files = unsigned(std::clamp<int64_t>(main["files"].value_or<int64_t>(1), 1, 100000));
    c.checkpoints = main["checkpoints"].value_or(false);
    c.allow_unresolved = main["allow_unresolved"].value_or(false);
    const std::string profile = main["profile"].value_or<std::string>("");
    for (unsigned p = 1; p < unsigned(Profile::count); ++p) if (profile == profile_name(Profile(p))) c.profile = Profile(p);

    if (const toml::array* a = root["section"].as_array()) for (const toml::node& n : *a) {
        const View v(n);
        SectionConfig s;
        s.name = v["name"].value_or<std::string>("");
        s.file = file(v["file"].value_or<std::string>(""));
        s.hash = v["hash"].value_or<std::string>("");
        s.address = number(v["address"]);
        s.resident = v["resident"].value_or(false);
        s.code = v["code"].value_or(true);
        s.says_resident = v["resident"].is_boolean();
        s.says_code = v["code"].is_boolean();
        s.literals_change = v["literals_change"].value_or(false);
        if (const toml::array* f = v["functions"].as_array()) for (const toml::node& e : *f)
            s.functions.push_back({number(View(e)["address"]), number(View(e)["size"]), View(e)["name"].value_or<std::string>("")});
        s.not_code = ranges(v["not_code"]);
        s.ignored = ranges(v["ignored"]);
        if (const toml::array* l = v["changing_literals"].as_array()) for (const toml::node& e : *l) s.changing_literals.insert(uint32_t(e.value_or<int64_t>(0)));
        if (const toml::array* t = v["jump_tables"].as_array()) for (const toml::node& e : *t) {
            std::vector<uint32_t>& targets = s.jump_tables[number(View(e)["jump"])];
            if (const toml::array* list = View(e)["targets"].as_array()) for (const toml::node& x : *list) targets.push_back(uint32_t(x.value_or<int64_t>(0)));
        }
        if (s.name.empty()) { *error = path + ": a [[section]] without a name"; return false; }
        c.sections.push_back(std::move(s));
    }
    if (const toml::array* a = root["copy"].as_array()) for (const toml::node& n : *a) {
        const View v(n);
        Copy copy{v["name"].value_or<std::string>(""), number(v["from"]), number(v["to"]), number(v["size"])};
        if (copy.size == 0 || (copy.to & 1) || (copy.from & 1)) { *error = path + ": a [[copy]] needs `from`, `to` (even addresses) and `size`"; return false; }
        if (copy.name.empty()) {
            char text[16];
            std::snprintf(text, sizeof text, "copy_%08X", unsigned(copy.to));
            copy.name = text;
        }
        c.copies.push_back(std::move(copy));
    }
    describe_copies(&c);
    if (const toml::array* a = root["hook"].as_array()) for (const toml::node& n : *a) c.hooks[number(View(n)["address"])] += View(n)["text"].value_or<std::string>("");

    if (c.program.empty() && c.sections.empty()) { *error = path + ": it names neither a `program` nor a [[section]]"; return false; }
    if (c.program.empty() && c.profile == Profile::none) { *error = path + ": without a `program`, [main] needs a `profile` (sh2 or sh4)"; return false; }
    *out = std::move(c);
    return true;
}

static bool read_bytes(const std::string& path, std::vector<uint8_t>* out) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    out->assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    return true;
}

bool read_program(const Config& config, Program* out, std::string* error) {
    Program p;
    if (!config.program.empty()) {
        if (!Program::load_file(config.program, &p, error)) return false;
    } else {
        p.profile = config.profile;
        p.name = config.name;
        p.entry = config.entry;
    }
    const auto called = [&](const std::string& name) {
        for (ProgramSection& e : p.sections) if (e.name == name) return &e;
        return static_cast<ProgramSection*>(nullptr);
    };
    // First the bytes: the sections that have a file here, then the copies, which are made from any of them.
    for (const SectionConfig& c : config.sections) {
        if (c.file.empty()) continue;
        ProgramSection* s = called(c.name);
        if (!s) {
            p.sections.push_back({c.name, c.address, {}, c.code, c.resident, {}});
            s = &p.sections.back();
        }
        if (!read_bytes(c.file, &s->bytes)) { *error = "cannot open " + c.file; return false; }
    }
    for (const Copy& c : config.copies) {
        const ProgramSection* from = p.section_at(c.from);
        if (!from || c.from - from->address + uint64_t(c.size) > from->bytes.size()) { *error = "the source of the copy " + c.name + " is not in the program"; return false; }
        const auto begin = from->bytes.begin() + (c.from - from->address);
        ProgramSection s{c.name, c.to, std::vector<uint8_t>(begin, begin + c.size), true, false, {}};
        for (const ProgramRange& r : from->ignored) if (r.address - c.from < c.size) s.ignored.push_back({r.address - c.from + c.to, r.size});
        p.functions.push_back({"", uint32_t(p.sections.size()), c.to, 0});
        p.sections.push_back(std::move(s));
    }
    // Then what the configuration knows about them.
    for (const SectionConfig& c : config.sections) {
        ProgramSection* s = called(c.name);
        if (!s) { *error = "the program has no section " + c.name; return false; }
        if (c.says_resident) s->resident = c.resident;
        if (c.says_code) s->code = c.code;
        s->ignored.insert(s->ignored.end(), c.ignored.begin(), c.ignored.end());
        if (!c.hash.empty()) {
            char text[24];
            std::snprintf(text, sizeof text, "%016llx", static_cast<unsigned long long>(code_hash(s->bytes.data(), uint32_t(s->bytes.size()))));
            if (c.hash != text) { *error = "section " + c.name + " is not the one that the configuration is for (" + text + ")"; return false; }
        }
        for (const KnownFunction& f : c.functions) p.functions.push_back({f.name, uint32_t(s - p.sections.data()), f.address, f.size});
    }
    for (const ProgramSection& s : p.sections) if (s.code && (s.address & 1)) { *error = "section " + s.name + " begins at an odd address"; return false; }
    if (!config.seeds.empty()) {
        std::ifstream f(config.seeds);                    // it need not exist yet
        std::string line;
        while (std::getline(f, line)) {
            std::istringstream words(line.substr(0, line.find(';')));
            std::string first, second;
            if (!(words >> first)) continue;
            words >> second;
            const std::string& digits = second.empty() ? first : second;
            char* end = nullptr;
            const uint32_t address = uint32_t(std::strtoul(digits.c_str(), &end, 16));
            if (*end) { *error = config.seeds + ": not an address: " + line; return false; }
            for (size_t i = 0; i < p.sections.size(); ++i) {
                const ProgramSection& s = p.sections[i];
                if ((second.empty() || s.name == first) && address - s.address < s.bytes.size()) p.functions.push_back({"", uint32_t(i), address, 0});
            }
        }
    }
    *out = std::move(p);
    return true;
}

}  // namespace nue::legacy::sh::recomp
