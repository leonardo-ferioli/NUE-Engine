#include "emit/out_files.hpp"
#include "nue_legacy/mips/module.hpp"

#include <algorithm>
#include <cstdio>

namespace nue::legacy::mips::recomp {

template <class... A> static std::string print(const char* format, A... a) {
    char text[256];
    std::snprintf(text, sizeof text, format, a...);
    return text;
}

std::string literal(const std::string& text) {
    std::string s = "\"";
    for (const char c : text) {
        const unsigned char u = static_cast<unsigned char>(c);
        if (c == '"' || c == '\\') { s += '\\'; s += c; }
        else if (u >= 0x20 && u < 0x7F) s += c;
        else s += print("\\%03o", unsigned(u));                          // three octal digits: what follows is never taken for part of it
    }
    return s + "\"";
}

static const char* profile_text(Profile p) {
    switch (p) {
    case Profile::iop: return "Profile::iop";
    case Profile::vr4300: return "Profile::vr4300";
    case Profile::r5900: return "Profile::r5900";
    case Profile::allegrex: return "Profile::allegrex";
    default: return "Profile::r3000a";
    }
}

std::string module_text(const Layout& l) {
    const Config& c = l.config;
    const Program& p = l.program;
    std::string s = "// Written by nue_mips_recomp: do not edit. What " + c.name + " consists of (nue_legacy/mips/module.hpp).\n#include \"" + c.name + ".h\"\n\n";

    std::string sections;
    for (size_t n = 0; n < l.sections().size(); ++n) {
        const Layout::Section& own = l.sections()[n];
        const ProgramSection& from = p.sections[own.index];
        std::vector<size_t> functions;
        for (size_t k = 0; k < l.analysis.functions.size(); ++k) if (l.analysis.functions[k].section == own.index) functions.push_back(k);
        std::sort(functions.begin(), functions.end(), [&](size_t a, size_t b) { return l.analysis.functions[a].address < l.analysis.functions[b].address; });
        if (!functions.empty()) {
            s += print("static const CodeEntry<MIPS_CONTEXT> entries_%zu_[] = {\n", n);
            for (const size_t k : functions) s += print("    {0x%X, 0x%X, ", l.analysis.functions[k].address - from.address, l.analysis.functions[k].size) + l.call(k) + "},\n";
            s += "};\n";
        }
        if (!own.relocated.empty()) {
            s += print("static const uint32_t relocated_%zu_[] = {", n);
            for (size_t k = 0; k < own.relocated.size(); ++k) s += print(k % 16 ? " 0x%X," : "\n    0x%X,", own.relocated[k]);
            s += "\n};\n";
        }
        std::vector<uint8_t> bytes = from.bytes;
        bytes.resize(own.size);
        const uint64_t hash = code_hash(bytes.data(), own.size, own.relocated.data(), uint32_t(own.relocated.size()));
        sections += "    {" + literal(from.name) + print(", 0x%08X, 0x%X, 0x%llXull, 0x%016llXull, ", from.address, own.size, static_cast<unsigned long long>(from.key), static_cast<unsigned long long>(hash));
        sections += (functions.empty() ? "nullptr" : print("entries_%zu_", n)) + print(", %zu, %s, ", functions.size(), c.checked_returns ? "true" : "false");
        sections += from.relocatable ? "&" + c.prefix + print("placed[%zu]", n) : std::string("nullptr");
        sections += (own.relocated.empty() ? std::string(", nullptr") : print(", relocated_%zu_", n)) + print(", %zu},\n", own.relocated.size());
    }
    if (!l.sections().empty()) {
        s += "uint32_t " + c.prefix + print("placed[%zu] = {", l.sections().size());
        for (size_t n = 0; n < l.sections().size(); ++n) s += print(n ? ", 0x%08X" : "0x%08X", p.sections[l.sections()[n].index].address);
        s += "};\nstatic const CodeSection<MIPS_CONTEXT> sections_[] = {      // name, address, size, key, hash, functions, resumable, placed, relocated\n" + sections + "};\n";
    }
    if (!p.imports.empty()) {
        s += "static const ImportStub imports_[] = {\n";
        for (const ProgramImport& i : p.imports) s += "    {" + literal(i.library) + ", " + literal(i.name) + print(", 0x%X, 0x%08X},\n", i.id, i.address);
        s += "};\nFunction<MIPS_CONTEXT>* " + c.prefix + print("import_slots[%zu] = {};\n", p.imports.size());
    }
    s += "\nextern const CodeModule<MIPS_CONTEXT> " + c.prefix + "module = {\n    kCodeModuleVersion, " + profile_text(p.profile) + ", " + (c.checked_returns ? "true" : "false") + ", " + literal(p.name.empty() ? c.name : p.name);
    s += print(", 0x%08X, 0x%08X,\n    ", p.entry, p.gp);
    s += (l.sections().empty() ? std::string("nullptr") : std::string("sections_")) + print(", %zu, ", l.sections().size());
    s += (p.imports.empty() ? std::string("nullptr, nullptr") : "imports_, " + c.prefix + "import_slots") + print(", %zu};\n", p.imports.size());
    return s;
}

}  // namespace nue::legacy::mips::recomp
