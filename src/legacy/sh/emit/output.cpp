// The files of the output: <name>.h with every declaration, <name>.<n>.cpp with the functions, <name>.module.cpp with what the run time has to know about them (out_module.cpp).
#include "emit/flow_function.hpp"
#include "emit/out_file.hpp"
#include "emit/out_module.hpp"

#include <algorithm>
#include <filesystem>
#include <system_error>

namespace nue::legacy::sh::recomp {
namespace {

std::string header(const Program& program, const Config& config, const Analysis& analysis, const Names& names) {
    const bool sh4 = program.profile == Profile::sh4;
    std::string out = kWritten;
    out += "#pragma once\n\n#define SH_PROFILE ::nue::legacy::sh::Profile::" + std::string(profile_name(program.profile)) + "\n";
    if (!config.runtime_header.empty()) out += "#include \"" + config.runtime_header + "\"\n";
    else if (big_endian(program.profile)) out += "#define SH_MEMORY ::nue::legacy::sh::FlatBigEndianMemory\n";
    out += "#include \"nue_legacy/sh/recomp.h\"\n";
    if (sh4) out += "#include \"nue_legacy/sh/ops/fpu.hpp\"\n#include \"nue_legacy/sh/ops/vector.hpp\"\n";
    out += "\nextern const ::nue::legacy::sh::CodeModule " + names.module() + ";\n\n";
    for (size_t f = 0; f < analysis.functions.size(); ++f) out += "SH_DECLARE(" + names.of(f) + ") SH_DECLARE(" + names.of(f) + "_original)\n";
    return out;
}

// Which of `files` a function goes in: by its address between the first and the last of the section, so that one more function moves none of the others to another file.
unsigned file_of(uint32_t address, uint32_t first, uint32_t last, unsigned files) { return unsigned(uint64_t(address - first) * files / (uint64_t(last - first) + 1)); }

}  // namespace

bool write_output(const Program& program, const Config& config, const Analysis& analysis, Problems& problems) {
    std::error_code error;
    std::filesystem::create_directories(config.output, error);   // what went wrong shows when the first file is written
    const std::string stem = config.output + "/" + config.name;
    const Names names(program, config, analysis);
    if (!write_file(stem + ".h", header(program, config, analysis, names))) return false;

    std::set<uint32_t> hooked;
    unsigned file = 0;
    size_t f = 0;                                                // functions are by section, then by address
    for (uint32_t s = 0; s < program.sections.size(); ++s) {
        size_t end = f;
        while (end < analysis.functions.size() && analysis.functions[end].section == s) ++end;
        if (!program.sections[s].code) { f = end; continue; }    // the analysis finds none there
        const uint32_t first = f < end ? analysis.functions[f].address : 0, last = f < end ? analysis.functions[end - 1].address : 0;
        for (unsigned n = 0; n < config.files; ++n, ++file) {
            std::string text = std::string(kWritten) + "#include \"" + config.name + ".h\"\n";
            for (; f < end && file_of(analysis.functions[f].address, first, last, config.files) == n; ++f) text += "\n" + FunctionWriter(program, config, analysis, names, f, problems, hooked).write();
            if (!write_file(stem + "." + std::to_string(file) + ".cpp", text)) return false;
        }
    }
    remove_files_from(stem, file);
    for (const auto& [address, text] : config.hooks) if (!hooked.count(address)) problems.add(address, "a hook at an address where no instruction begins");
    return write_file(stem + ".module.cpp", module_text(program, config, analysis, names));
}

}  // namespace nue::legacy::sh::recomp
