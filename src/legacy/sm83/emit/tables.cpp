// <name>.h, with what a port uses, and <name>.program.cpp, with how the run loop finds a function: for each bank as each window shows it, 64 pages of 256 addresses with the number of the function that can be
// entered there. Only pages with code are written.
#include "emit/emit_text.hpp"
#include "emit/files.hpp"
#include "emit/output.hpp"
#include "nue_legacy/sm83/program.hpp"

#include <algorithm>
#include <array>
#include <iterator>
#include <string_view>

namespace nue::legacy::sm83::recomp {
namespace {

const char* const kContext = "::nue::legacy::sm83::Context& c";

// Words that a name inside of a namespace cannot be: those of C++, and what the C library has as macros.
constexpr std::string_view kWords[] = {
    "alignas", "alignof", "and", "and_eq", "asm", "auto", "bitand", "bitor", "bool", "break", "case", "catch", "char", "char16_t", "char32_t", "char8_t", "class", "co_await", "co_return", "co_yield", "compl", "concept",
    "const", "const_cast", "consteval", "constexpr", "constinit", "continue", "decltype", "default", "delete", "do", "double", "dynamic_cast", "else", "enum", "explicit", "export", "extern", "false", "float", "for",
    "friend", "goto", "if", "inline", "int", "long", "mutable", "namespace", "new", "noexcept", "not", "not_eq", "nullptr", "operator", "or", "or_eq", "private", "protected", "public", "register", "reinterpret_cast",
    "requires", "return", "short", "signed", "sizeof", "static", "static_assert", "static_cast", "struct", "switch", "template", "this", "thread_local", "throw", "true", "try", "typedef", "typeid", "typename", "union",
    "unsigned", "using", "virtual", "void", "volatile", "wchar_t", "while", "xor", "xor_eq",
    "EOF", "NULL", "assert", "errno", "linux", "nue", "offsetof", "stderr", "stdin", "stdout", "unix", "NAN", "INFINITY", "BUFSIZ", "EXIT_FAILURE", "EXIT_SUCCESS",
    "CONST", "DELETE", "DOMAIN", "ERROR", "FAR", "IN", "NEAR", "OPTIONAL", "OUT", "OVERFLOW", "UNDERFLOW", "VOID", "far", "interface", "max", "min", "near", "small"};

std::string row(const std::string& values, size_t n, size_t in_a_row) { return (n % in_a_row == 0 ? "\n    " : " ") + values + ","; }

// Each hook's function once, in the order of the addresses.
std::vector<std::string> hook_functions(const Output& o) {
    std::vector<std::string> names;
    for (const Location& where : o.hooked) for (const Hook& h : o.config.hooks) if (h.where == where && std::find(names.begin(), names.end(), h.function) == names.end()) names.push_back(h.function);
    return names;
}

const Run* run_at(const Output& o, const Location& where) {
    for (const Run& r : o.runs) if (r.begin().window == where.window && r.begin().bank == where.bank && std::binary_search(r.code.begin(), r.code.end(), where)) return &r;
    return nullptr;
}

}  // namespace

std::string cpp_name(const std::string& text) {
    std::string out;
    for (char c : text) out += (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ? c : '_';
    if (out.empty() || (out[0] >= '0' && out[0] <= '9')) out.insert(0, "f_");
    if (std::find(std::begin(kWords), std::end(kWords), out) != std::end(kWords)) out += '_';
    return out;
}

std::string header_text(const Output& o) {
    const std::string& prefix = o.config.prefix;
    std::string out = std::string(kWritten) + "#pragma once\n\n#include \"nue_legacy/sm83/program.hpp\"\n\nextern const ::nue::legacy::sm83::Program " + prefix + "program;\n\n";
    out += "// Each is entered at c.pc, at any of its instructions, and comes back when control leaves it or c.deadline is there.\n";
    for (const Run& r : o.runs) out += "void " + r.name + "(" + kContext + ");" + print("          // %02X:%04X to %04X", r.begin().bank, r.begin().address, r.end - 1) + "\n";

    if (!o.hooked.empty()) {
        out += "\n// The port has these. One runs whenever control arrives at its place; it leaves c.pc, c.sp and c.now as what it replaces would, or calls that: the function above that has the place.\n";
        for (const std::string& f : hook_functions(o)) out += "void " + f + "(" + kContext + ");\n";
    }

    std::string names;
    std::set<std::string> used;
    for (const auto& [where, name] : o.analysis.names) {
        const Run* r = name.empty() ? nullptr : run_at(o, where);
        if (!r) continue;                                          // data, or left to the interpreter
        std::string n = cpp_name(name);
        if (!used.insert(n).second) {                              // two names that differ in a sign that C++ does not have, or one name in two banks
            n += print("_%02X_%04X", where.bank, where.address);
            used.insert(n);
        }
        names += "inline constexpr ::nue::legacy::sm83::Function& " + n + " = " + r->name + ";" + print("          // %02X:%04X", where.bank, where.address) + "\n";
    }
    if (!names.empty()) out += "\n// The names of the configuration and of the symbol file: the function that has the place.\nnamespace " + prefix + "names {\n" + names + "}\n";
    return out;
}

std::string program_text(const Output& o, const RamFile& ram) {
    using Page = std::array<unsigned, 256>;
    std::map<std::pair<unsigned, unsigned>, std::map<unsigned, Page>> views;         // (window, bank) -> page -> numbers of functions
    const auto put = [&](const Location& where, unsigned number) { views[{where.window, where.bank}].try_emplace(where.address >> 8 & 63, Page{}).first->second[where.address & 255] = number; };
    std::string functions = "\n    nullptr,";
    for (size_t n = 0; n < o.runs.size(); ++n) {
        functions += row(o.runs[n].name, n, 6);
        for (const Location& where : o.runs[n].code) put(where, unsigned(n) + 1);
    }
    const std::vector<std::string> hooks = hook_functions(o);
    for (size_t n = 0; n < hooks.size(); ++n) functions += row(hooks[n], n, 6);
    for (const Hook& h : o.config.hooks) {                         // in the place of the translation, which stays callable by its name
        if (o.hooked.count(h.where)) put(h.where, unsigned(o.runs.size() + 1 + size_t(std::find(hooks.begin(), hooks.end(), h.function) - hooks.begin())));
    }

    std::string out = std::string(kWritten) + "#include \"" + o.config.name + ".h\"\n\nusing namespace nue::legacy::sm83;\n";
    if (ram.blocks) out += "\nextern const RamBlock " + o.config.prefix + "ram_blocks[];\n";
    out += "\nnamespace {\n";
    for (const auto& [place, pages] : views) {
        const std::string name = print("w%u_b%03u", place.first, place.second);
        const auto page_name = [&, high = place.first * 64](unsigned page) { return "page_" + name + print("_%02X", high + page); };          // by the high byte of the address
        std::array<bool, 64> there{};
        for (const auto& [page, numbers] : pages) {
            there[page] = true;
            out += "\nconst uint16_t " + page_name(page) + "[256] = {";
            for (size_t n = 0; n < numbers.size(); ++n) out += row(print("%u", numbers[n]), n, 32);
            out += "\n};\n";
        }
        out += "\nconst uint16_t* const view_" + name + "[64] = {";
        for (size_t n = 0; n < there.size(); ++n) out += row(there[n] ? page_name(unsigned(n)) : std::string("nullptr"), n, 8);
        out += "\n};\n";
    }
    out += "\nconst uint16_t* const* const views[2 * kBanks] = {";
    const size_t last = views.empty() ? 0 : views.rbegin()->first.first * size_t(kBanks) + views.rbegin()->first.second + 1;          // the rest of the array is null by itself
    for (size_t n = 0; n < last; ++n) out += row(views.count({unsigned(n / kBanks), unsigned(n % kBanks)}) ? print("view_w%u_b%03u", unsigned(n / kBanks), unsigned(n % kBanks)) : std::string("nullptr"), n, 16);
    if (!last) out += "nullptr";
    out += "\n};\n\nFunction* const functions[] = {" + functions + "\n};\n\n}  // namespace\n\n";

    const std::vector<uint8_t>& rom = o.config.rom;
    out += "const Program " + o.config.prefix + "program = {\n";
    out += print("    %u,                                    // the version of the tool that wrote this\n    uint32_t(sizeof(Context)),\n", unsigned(kProgramVersion));
    out += print("    {%uu, 0x%016llXull},          // the ROM: bytes, hash\n", unsigned(rom.size()), static_cast<unsigned long long>(rom_hash(rom.data(), rom.size())));
    out += "    views, functions, " + (ram.blocks ? o.config.prefix + print("ram_blocks, %u", ram.blocks) : std::string("nullptr, 0")) + "\n};\n";
    return out;
}

}  // namespace nue::legacy::sm83::recomp
