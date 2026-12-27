// The files:
//
//   ppc_config.h          the processor and the options that change a macro
//   <name>.<n>.cpp        the code, cut by address. Each declares only the functions its own text names, so that a function more or less rebuilds one file
//   <name>.module.cpp     the PPCModule: from addresses to functions
//   <name>.h              for the port: every function and the module. No file of the code includes it
#include "recomp/emitter.hpp"

#include <algorithm>
#include <fstream>
#include <sstream>

namespace nue::legacy::ppc::tool {
namespace {
constexpr const char* kWritten = "// Written by nue_ppc_recomp.\n";
constexpr const char* kIncludes = "#include \"ppc_config.h\"\n#include \"nue_legacy/ppc/code.h\"\n\nusing namespace nue::legacy::ppc;\n\n";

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
    std::string s = fmt::format("{}#pragma once\n#define PPC_CONFIG_H_INCLUDED\n", kWritten);
    s += fmt::format("#define PPC_PROFILE_{}\n", u.cpu->macro);
    if (u.options.slow_above) s += fmt::format("#define PPC_SLOW_ABOVE 0x{:X}u\n", u.options.slow_above);
    if (u.options.ordered_memory) s += "#define PPC_ORDERED_MEMORY\n";
    if (u.options.hardware_fences) s += "#define PPC_HARDWARE_FENCES\n";
    return s;
}

std::string declare_bases(const Unit& u) { return u.program.relocatable ? fmt::format("extern uint32_t {}_bases[{}];\n", u.program.name, u.program.sections.size()) : std::string(); }

// Which file an address goes to: the executable sections one after the other, cut into equal parts. What the analysis finds does not move the cuts.
class Cuts {
public:
    Cuts(const Unit& u, uint32_t files) {
        uint64_t total = 0;
        for (const Section& s : u.program.sections) if (s.execute && !s.bytes.empty()) { parts_.push_back({s.address, uint32_t(s.bytes.size()), total}); total += s.bytes.size(); }
        size_ = std::max<uint64_t>((total + files - 1) / files, 4);
        if (size_ >= 65536) size_ = (size_ + 4095) & ~uint64_t(4095);                    // and a patch that makes the program a little longer moves none either
        last_ = files - 1;
    }
    size_t file(uint32_t address) const {
        for (const Part& p : parts_) if (address - p.address < p.size) return size_t(std::min<uint64_t>((p.before + (address - p.address)) / size_, last_));
        return 0;
    }
private:
    struct Part { uint32_t address, size; uint64_t before; };
    std::vector<Part> parts_;
    uint64_t size_ = 4, last_ = 0;
};

// The functions a text names: <program>_<8 digits>.
void find_names(const Unit& u, const std::string& text, std::set<uint32_t>& used) {
    const std::string prefix = u.program.name + "_";
    for (size_t at = text.find(prefix); at != std::string::npos; at = text.find(prefix, at + prefix.size())) {
        uint32_t address = 0, digits = 0;
        for (size_t k = at + prefix.size(); k < text.size() && digits < 9; ++k, ++digits) {
            const char c = text[k];
            if (c >= '0' && c <= '9') address = address << 4 | uint32_t(c - '0');
            else if (c >= 'A' && c <= 'F') address = address << 4 | uint32_t(c - 'A' + 10);
            else break;
        }
        if (digits == 8 && u.functions.contains(address)) used.insert(address);
    }
}

std::string mapping(const Unit& u, uint32_t address, const std::string& function) {
    const uint32_t section = u.program.relocatable ? u.section_of(address) : 0;
    const std::string place = u.program.relocatable ? fmt::format("0x{:X}, {}", address - section_place(section), section) : fmt::format("0x{:X}, kPpcAbsolute", address);
    return fmt::format("    {{{}, reinterpret_cast<PPCAnyFunction>(&{})}},\n", place, function);
}

std::string module_text(const Unit& u) {
    const std::string& name = u.program.name;
    std::string functions;
    size_t count = 0;
    for (const auto& [address, f] : u.functions) {
        functions += mapping(u, address, f.name);
        for (const uint32_t entry : f.entries) functions += mapping(u, entry, f.name);
        count += 1 + f.entries.size();
    }
    std::string s = fmt::format("{}#include \"{}.h\"\n\n", kWritten, name);
    if (u.program.relocatable) s += fmt::format("uint32_t {}_bases[{}] = {{}};           // the bridge writes them when the game has linked the module\n\n", name, u.program.sections.size());
    s += fmt::format("static const PPCFuncMapping kFunctions[] = {{\n{}    {{0, 0, nullptr}}}};\n\n", functions);
    s += fmt::format("const PPCModule {}_module = {{kPpcCodeVersion, Cpu({}), \"{}\", 0x{:X}ull, kFunctions, {}, ", name, uint32_t(u.program.cpu), name, u.hash, count);
    s += u.program.relocatable ? fmt::format("{}_bases, {}}};\n", name, u.program.sections.size()) : std::string("nullptr, 0};\n");
    return s;
}

std::string header_text(const Unit& u) {
    std::string s = fmt::format("{}#pragma once\n{}", kWritten, kIncludes);
    if (u.program.relocatable) {
        s += "// The section and the offset of a function are in its name: ";
        s += fmt::format("{}_{:08X} is at offset 0x10 of section 1. The same numbers stand for its functions in the configuration.\n", u.program.name, section_place(1) + 0x10);
        s += declare_bases(u);
    }
    for (const auto& [address, f] : u.functions) s += fmt::format("PPC_FUNC({});\n", f.name);
    return s + fmt::format("extern const PPCModule {}_module;\n", u.program.name);
}
}  // namespace

bool write_files(Unit& u, std::string* error) {
    settle_functions(u);
    Texts texts;
    for (const auto& [address, f] : u.functions) texts.emplace(address, translate(u, f));
    improve(u, texts);

    const Cuts cuts(u, u.options.files);
    std::vector<std::string> code(u.options.files);
    for (const auto& [address, text] : texts) code[cuts.file(address)] += text;

    std::error_code ignored;
    const std::filesystem::path& out = u.options.out;
    const std::string& name = u.program.name;
    std::filesystem::create_directories(out, ignored);
    bool ok = write(out / "ppc_config.h", config_text(u), error) && write(out / (name + ".h"), header_text(u), error) && write(out / (name + ".module.cpp"), module_text(u), error);
    for (size_t n = 0; ok && n < code.size(); ++n) {
        std::set<uint32_t> used;
        find_names(u, code[n], used);
        std::string head = fmt::format("{}{}{}", kWritten, kIncludes, declare_bases(u));
        for (const uint32_t address : used) head += fmt::format("PPC_FUNC({});\n", u.functions.at(address).name);
        ok = write(out / fmt::format("{}.{}.cpp", name, n), head + "\n" + code[n], error);
    }
    // Files of an earlier run that made more of them: a port that compiles whatever is in the folder would have functions twice.
    for (size_t n = code.size(); ok && std::filesystem::remove(out / fmt::format("{}.{}.cpp", name, n), ignored);) ++n;
    return ok;
}

}  // namespace nue::legacy::ppc::tool
