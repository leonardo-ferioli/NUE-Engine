#include "config/config.hpp"

#define TOML_EXCEPTIONS 0
#include <toml++/toml.hpp>

#include <filesystem>
#include <sstream>

namespace nue::legacy::mips::recomp {

static uint32_t number(const toml::node_view<const toml::node>& n) { return uint32_t(n.value_or<int64_t>(0)); }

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
    auto file = [&](const char* key) {
        const std::string v = root["main"][key].value_or<std::string>("");
        return v.empty() ? v : (folder / v).lexically_normal().generic_string();
    };
    Config c;
    const auto main = root["main"];
    c.program = file("program");
    c.elf = file("elf");
    c.output = root["main"]["output"] ? file("output") : (folder / "generated").generic_string();
    c.analysis = file("analysis");
    c.name = main["name"].value_or<std::string>("game");
    c.prefix = main["prefix"].value_or<std::string>("");
    c.runtime_header = main["runtime_header"].value_or<std::string>("");
    c.files = unsigned(main["files"].value_or<int64_t>(1));
    c.checked_returns = main["checked_returns"].value_or(false);
    c.checkpoints = main["checkpoints"].value_or(false);
    c.allow_unresolved = main["allow_unresolved"].value_or(false);
    const std::string profile = main["profile"].value_or<std::string>("");
    for (unsigned p = 1; p < unsigned(Profile::count); ++p) if (profile == profile_name(Profile(p))) c.profile = Profile(p);
    if (c.program.empty() == c.elf.empty()) { *error = path + ": [main] needs `program` or `elf`, and only one of them"; return false; }
    if (!c.elf.empty() && c.profile == Profile::none) { *error = path + ": `elf` needs a `profile` (r3000a, iop, vr4300, r5900 or allegrex)"; return false; }
    if (c.files == 0) c.files = 1;

    if (const toml::array* a = main["functions"].as_array()) for (const toml::node& n : *a) {
        const toml::node_view<const toml::node> v(n);
        c.functions.push_back({number(v["address"]), number(v["size"]), v["name"].value_or<std::string>("")});
    }
    if (const toml::array* a = main["not_code"].as_array()) for (const toml::node& n : *a) {
        const toml::node_view<const toml::node> v(n);
        c.not_code.push_back({number(v["address"]), number(v["size"])});
    }
    if (const toml::array* a = main["jump_tables"].as_array()) for (const toml::node& n : *a) {
        const toml::node_view<const toml::node> v(n);
        std::vector<uint32_t>& targets = c.jump_tables[number(v["jump"])];
        if (const toml::array* t = v["targets"].as_array()) for (const toml::node& e : *t) targets.push_back(uint32_t(e.value_or<int64_t>(0)));
    }
    if (const toml::array* a = main["device_accesses"].as_array()) for (const toml::node& n : *a) c.device_accesses.insert(uint32_t(n.value_or<int64_t>(0)));
    if (const toml::array* a = root["host"]["functions"].as_array()) for (const toml::node& n : *a) {
        const toml::node_view<const toml::node> v(n);
        c.host_functions.push_back({v["library"].value_or<std::string>(""), v["name"].value_or<std::string>(""), number(v["id"]), number(v["address"])});
    }
    if (const toml::array* a = root["hook"].as_array()) for (const toml::node& n : *a) {
        const toml::node_view<const toml::node> v(n);
        c.hooks[number(v["address"])] += v["text"].value_or<std::string>("");
    }
    *out = std::move(c);
    return true;
}

bool suits(const Config& config, const Program& program, std::string* error) {
    if (program.profile == Profile::none || program.profile == Profile::rsp) {
        *error = std::string("a program for the processor `") + profile_name(program.profile) + "` is not translated by this tool";
        return false;
    }
    for (const char c : config.prefix) if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_') || (config.prefix[0] >= '0' && config.prefix[0] <= '9')) {
        *error = "`prefix` is put before every name: letters, digits and _, and no digit first";
        return false;
    }
    // Code with checked_returns looks for ctx.pc among the addresses of its labels, which are constants.
    if (config.checked_returns) for (const ProgramSection& s : program.sections) if (s.relocatable && s.code) {
        *error = "the section " + s.name + " can be loaded anywhere, and `checked_returns` is for code at a fixed address: turn it off, or give the program an address";
        return false;
    }
    return true;
}

}  // namespace nue::legacy::mips::recomp
