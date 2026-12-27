#include "emit/out_names.hpp"

#include <cstdio>

namespace nue::legacy::sh::recomp {

std::string Names::identifier(const std::string& text) {
    std::string out;
    for (char c : text) out += (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ? c : '_';
    if (out.empty() || (out[0] >= '0' && out[0] <= '9')) out.insert(0, "f_");
    return out;
}

Names::Names(const Program& program, const Config& config, const Analysis& analysis) : module_(config.prefix + "module") {
    std::set<std::string> used = {module_};
    const auto take = [&](const std::string& name) {
        if (used.count(name) || used.count(name + "_original")) return false;
        used.insert(name);
        used.insert(name + "_original");
        names_.push_back(name);
        return true;
    };
    // What begins with an underscore belongs to the host too: compilers of the family put one in front of every name.
    const auto symbol = [&](const std::string& name) {
        const std::string s = config.prefix + name;
        return s[0] == '_' ? "guest" + s : taken_by_the_host(s) ? "guest_" + s : s;
    };
    for (const GuestFunction& f : analysis.functions) {
        char address[16];
        std::snprintf(address, sizeof address, "%08X", unsigned(f.address));
        const std::string base = f.name.empty() ? std::string("sub_") + address : identifier(f.name);
        const std::string section = identifier(program.sections[f.section].name);
        if (take(symbol(base)) || take(symbol(section + "_" + base)) || take(symbol(section + "_" + base + "_" + address))) continue;
        for (unsigned n = 2; !take(symbol(section + "_" + base + "_" + address + "_" + std::to_string(n))); ++n) {}          // two sections of one name at one address
    }
}

}  // namespace nue::legacy::sh::recomp
