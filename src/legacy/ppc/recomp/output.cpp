// The files: ppc_config.h, <name>.h (declarations), <name>.<n>.cpp (code, cut by address so that a change rebuilds one file), <name>.module.cpp (the PPCModule).
#include "recomp/emitter.hpp"

#include <algorithm>
#include <fstream>
#include <sstream>

namespace nue::legacy::ppc::tool {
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

std::string config_text(const Unit& u) {
    std::string s = "// Written by nue_ppc_recomp.\n#pragma once\n#define PPC_CONFIG_H_INCLUDED\n";
    s += fmt::format("#define PPC_PROFILE_{}\n", u.cpu->macro);
    if (u.options.slow_above) s += fmt::format("#define PPC_SLOW_ABOVE 0x{:X}u\n", u.options.slow_above);
    if (u.options.ordered_memory) s += "#define PPC_ORDERED_MEMORY\n";
    if (u.options.hardware_fences) s += "#define PPC_HARDWARE_FENCES\n";
    return s;
}
}  // namespace

bool write_files(Unit& u, std::string* error) {
    std::error_code code;
    std::filesystem::create_directories(u.options.out, code);
    const std::string& name = u.program.name;
    const std::string head = fmt::format("// Written by nue_ppc_recomp.\n#include \"{}.h\"\n\n", name);

    std::string declarations = "// Written by nue_ppc_recomp.\n#pragma once\n#include \"ppc_config.h\"\n#include \"nue_legacy/ppc/code.h\"\n\nusing namespace nue::legacy::ppc;\n\n";
    for (const auto& [address, f] : u.functions) declarations += fmt::format("PPC_FUNC({});\n", f.name);
    declarations += fmt::format("extern const PPCModule {}_module;\n", name);

    uint32_t low = 0xFFFFFFFF, high = 0;
    for (const auto& [address, f] : u.functions) { low = std::min(low, address); high = std::max(high, address + f.size); }
    const uint64_t part = u.functions.empty() ? 1 : (uint64_t(high - low) + u.options.files - 1) / u.options.files;
    std::vector<std::string> files(u.options.files, head);
    Texts texts;
    for (const auto& [address, f] : u.functions) texts.emplace(address, translate(u, f));
    improve(u, texts);
    for (const auto& [address, text] : texts) files[size_t((address - low) / part)] += text;
    std::string table;
    for (const auto& [address, f] : u.functions) {
        table += fmt::format("    {{0x{:X}, kPpcAbsolute, reinterpret_cast<PPCAnyFunction>(&{})}},\n", address, f.name);
        for (const uint32_t entry : f.entries) table += fmt::format("    {{0x{:X}, kPpcAbsolute, reinterpret_cast<PPCAnyFunction>(&{})}},\n", entry, f.name);
    }
    size_t count = u.functions.size();
    for (const auto& [address, f] : u.functions) count += f.entries.size();
    const std::string module = head + fmt::format("static const PPCFuncMapping kFunctions[] = {{\n{}    {{0, 0, nullptr}}}};\n\nconst PPCModule {}_module = {{kPpcCodeVersion, Cpu({}), \"{}\", 0x{:X}ull, "
        "kFunctions, {}, nullptr, 0}};\n", table, name, uint32_t(u.program.cpu), name, code_hash(u.program), count);

    bool ok = write(u.options.out / "ppc_config.h", config_text(u), error) && write(u.options.out / (name + ".h"), declarations, error) && write(u.options.out / (name + ".module.cpp"), module, error);
    for (size_t i = 0; ok && i < files.size(); ++i) ok = write(u.options.out / fmt::format("{}.{}.cpp", name, i), files[i], error);
    return ok;
}

}  // namespace nue::legacy::ppc::tool
