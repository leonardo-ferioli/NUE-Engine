#include "emit/groups.hpp"
#include "emit/out_files.hpp"

namespace nue::legacy::mips::recomp {

static const char* context_name(Profile p) {
    switch (p) {
    case Profile::vr4300: return "Vr4300Context";
    case Profile::r5900: return "R5900Context";
    case Profile::allegrex: return "AllegrexContext";
    default: return "R3000Context";
    }
}

std::string header_text(const Layout& l) {
    const Config& c = l.config;
    std::string s = "// Written by nue_mips_recomp: do not edit. The functions of " + c.name + " (" + profile_name(l.program.profile) + ") as C++; the words are those of nue_legacy/mips/recomp.h.\n#pragma once\n\n";
    // Another module of the same program may have defined them for its own processor. The words are expanded where they are used, so the header read last decides: include the one whose functions a file defines last.
    s += std::string("#undef MIPS_CONTEXT\n#define MIPS_CONTEXT ::nue::legacy::mips::") + context_name(l.program.profile) + "\n";
    s += "#undef MIPS_MODULE_PREFIX\n#define MIPS_MODULE_PREFIX " + c.prefix + "\n";
    if (c.checked_returns) s += "#ifndef MIPS_CHECKED_RETURNS\n#define MIPS_CHECKED_RETURNS\n#endif\n";
    if (!c.runtime_header.empty()) s += "#include \"" + c.runtime_header + "\"\n";
    s += "#include \"nue_legacy/mips/recomp.h\"\n";
    for (const std::string& name : ops_headers(l.program.profile)) s += "#include \"" + name + "\"\n";
    s += "\nextern const CodeModule<MIPS_CONTEXT> " + c.prefix + "module;\n";
    if (!l.program.imports.empty()) s += "extern Function<MIPS_CONTEXT>* " + c.prefix + "import_slots[" + std::to_string(l.program.imports.size()) + "];       // in the order of the module's imports\n";
    if (!l.sections().empty()) s += "extern uint32_t " + c.prefix + "placed[" + std::to_string(l.sections().size()) + "];       // where each section of the module is now\n";
    s += "\n";
    for (size_t k = 0; k < l.analysis.functions.size(); ++k) s += "MIPS_DECLARE(" + l.name(k) + ") MIPS_DECLARE(" + l.name(k) + "_original)\n";
    return s;
}

std::string code_text(const Layout& l, const std::string& functions) {
    std::string s = "// Written by nue_mips_recomp: do not edit.\n#include \"" + l.config.name + ".h\"\n\n";
    // Programs of these two change the rounding mode while they run (rounding.hpp): the compiler must not move an operation across the change, nor work it out by itself.
    if (l.program.profile == Profile::vr4300 || l.program.profile == Profile::allegrex) s += "#pragma STDC FENV_ACCESS ON\n\n";
    return s + functions;
}

}  // namespace nue::legacy::mips::recomp
