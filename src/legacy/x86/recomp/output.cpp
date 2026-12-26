// The files: x86_config.h, <name>.h (declarations), <name>.<n>.cpp (code, cut by address so that a change rebuilds one file), <name>.module.cpp (the X86Module).
#include "recomp/emitter.hpp"

#include "nue_legacy/x86/module.h"

#include <algorithm>
#include <fstream>
#include <sstream>

namespace nue::legacy::x86::tool {
namespace {
bool write(const std::filesystem::path& path, const std::string& text, std::string* error) {
    {
        std::ifstream old(path, std::ios::binary);
        std::stringstream was;
        if (old && (was << old.rdbuf(), was.str() == text)) return true;                 // unchanged: the compiler has nothing to do
    }
    std::ofstream out(path, std::ios::binary);
    out << text;
    out.close();
    if (!out && error) *error = "cannot write " + path.string();
    return bool(out);
}

std::string config_text(const Options& o) {
    std::string s = "// Written by nue_x86_recomp.\n#pragma once\n#define X86_CONFIG_H_INCLUDED\n";
    if (o.high) s += fmt::format("#define X86_HIGH 0x{:X}u\n", o.high);
    if (o.alias_size) s += fmt::format("#define X86_ALIAS 0x{:X}u\n#define X86_ALIAS_SIZE 0x{:X}u\n#define X86_ALIAS_TO 0x{:X}u\n", o.alias, o.alias_size, o.alias_to);
    return s;
}
}  // namespace

bool write_files(Unit& u, std::string* error) {
    std::error_code code;
    std::filesystem::create_directories(u.options.out, code);
    const std::string& name = u.program.name;
    const std::string head = fmt::format("// Written by nue_x86_recomp.\n#include \"{}.h\"\n\n", name);

    std::string declarations = "// Written by nue_x86_recomp.\n#pragma once\n#include \"x86_config.h\"\n#include \"nue_legacy/x86/code.h\"\n\nusing namespace nue::legacy::x86;\n\n";
    std::string table;
    uint32_t low = 0xFFFFFFFF, high = 0;
    for (const auto& [address, f] : u.functions) {
        declarations += fmt::format("X86_FUNC({});\n", f.name);
        table += fmt::format("    {{0x{:X}u, {}, &{}}},\n", address, f.start == Start::Resume ? "kFunctionResume" : "kFunctionPlain", f.name);
        low = std::min(low, address);
        high = std::max(high, address);
    }
    declarations += fmt::format("extern const X86Module {}_module;\n", name);

    const uint64_t part = u.functions.empty() ? 1 : (uint64_t(high - low) + u.options.files) / u.options.files;
    std::vector<std::string> files(u.options.files, head);
    for (const auto& [address, f] : u.functions) files[size_t((address - low) / part)] += translate(u, f);
    const std::string module = head + fmt::format("static const X86FunctionEntry kFunctions[] = {{\n{}    {{0, 0, nullptr}}}};\n\nconst X86Module {}_module = {{kX86CodeVersion, \"{}\", 0x{:X}u, 0x{:X}ull, "
        "kFunctions, {}u}};\n", table, name, name, u.program.entry, code_hash(u.program), u.functions.size());

    bool ok = write(u.options.out / "x86_config.h", config_text(u.options), error) && write(u.options.out / (name + ".h"), declarations, error) && write(u.options.out / (name + ".module.cpp"), module, error);
    for (size_t i = 0; ok && i < files.size(); ++i) ok = write(u.options.out / fmt::format("{}.{}.cpp", name, i), files[i], error);
    return ok && (u.options.report.empty() || write_report(u, error));
}

}  // namespace nue::legacy::x86::tool
