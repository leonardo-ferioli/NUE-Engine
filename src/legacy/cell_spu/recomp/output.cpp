// The files:
//
//   <name>.<n>.cpp        the code, cut by address. Each declares only the functions its own text names, so that a function more or less rebuilds one file
//   <name>.image.cpp      the SPUImage: the bytes that were translated, their hash, and from addresses to functions
//   <name>.h              for the port: the image, and every function. No file of the code includes it
#include "nue_legacy/cell_spu/runtime.hpp"
#include "recomp/unit.hpp"

#include <fmt/format.h>

#include <algorithm>
#include <fstream>
#include <iterator>
#include <sstream>

namespace nue::legacy::cell_spu::tool {
namespace {
constexpr const char* kWritten = "// Written by nue_spu_recomp.\n";
constexpr const char* kUsing = "using namespace nue::legacy::cell_spu;\n\n";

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

bool hexadecimal(char c) { return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'F'); }
// The functions that a text names: <program>_ and five digits.
std::string declarations(const std::string& program, const std::string& text) {
    const std::string begin = program + "_";
    std::set<std::string> names;
    for (size_t at = text.find(begin); at != std::string::npos; at = text.find(begin, at + 1)) {
        const size_t digits = at + begin.size();
        if (digits + 5 <= text.size() && std::all_of(text.begin() + ptrdiff_t(digits), text.begin() + ptrdiff_t(digits + 5), hexadecimal)) names.insert(text.substr(at, begin.size() + 5));
    }
    std::string s;
    for (const std::string& name : names) s += fmt::format("SPU_FUNC({});\n", name);
    return s;
}

std::string names_of(const Unit& u, uint32_t address) {             // "// main", from the symbols
    std::string s;
    for (const Symbol& symbol : u.program.symbols) {
        if (symbol.address != address || symbol.name.empty()) continue;
        s += s.empty() ? "// " : ", ";
        for (const char c : symbol.name) s += c >= ' ' && c < 127 && c != '\\' ? c : '?';
    }
    return s.empty() ? s : s + "\n";
}

std::vector<std::string> code_texts(const Unit& u) {
    const std::string head = std::string(kWritten) + (u.options.exact_float ? "#define SPU_EXACT_FLOAT 1\n" : "") + "#include \"nue_legacy/cell_spu/code.h\"\n\n" + kUsing;
    std::vector<std::string> code(u.options.files);
    const uint32_t part = std::max((u.end - u.begin + u.options.files - 1) / u.options.files, 4u);
    for (const auto& [start, f] : u.functions) code[std::min((start - u.begin) / part, u.options.files - 1)] += names_of(u, start) + translate(u, f) + "\n";
    std::vector<std::string> texts;
    for (const std::string& text : code) texts.push_back(text.empty() ? head : head + declarations(u.program.name, text) + "\n" + text);
    return texts;
}

std::string image_text(const Unit& u) {
    const std::span<const uint8_t> code(u.program.memory.data() + u.begin, u.end - u.begin);
    std::map<uint32_t, const Function*> places;                     // every place that can be entered
    for (const auto& [start, f] : u.functions) {
        places[u.offset(start)] = &f;
        for (const uint32_t entry : f.entries) places[u.offset(entry)] = &f;
    }
    std::string s = fmt::format("{}#include \"{}.h\"\n\n{}namespace {{\n", kWritten, u.program.name, kUsing);
    if (u.options.bytes) {
        s += "alignas(16) const uint8_t bytes[] = {";
        for (size_t n = 0; n < code.size(); ++n) s += fmt::format("{}0x{:02X},", n % 32 ? "" : "\n    ", code[n]);
        s += "\n};\n";
    }
    s += "const SPUFuncMapping functions[] = {\n";
    for (const auto& [place, f] : places) s += fmt::format("    {{0x{:05X}, {}}},\n", place, f->name);
    s += "};\n}  // namespace\n\n";
    const uint64_t start = code.size() >= 16 ? code_hash(code.first(16)) : 0;
    s += fmt::format("const SPUImage {0}_image = {{{1}, \"{0}\", {2}, 0x{3:05X}, 0x{4:X}, 0x{5:016X}ull, {6}, functions, {7}, 0x{8:016X}ull}};\n", u.program.name, kSpuCodeVersion, u.options.relocatable,
                     u.options.relocatable ? 0 : u.begin, code.size(), code_hash(code), u.options.bytes ? "bytes" : "nullptr", places.size(), start);
    return s;
}

std::string header_text(const Unit& u) {
    std::string s = fmt::format("{}#pragma once\n#include \"nue_legacy/cell_spu/code.h\"\n\nextern const nue::legacy::cell_spu::SPUImage {}_image;        // add_image() makes run() use it\n\n", kWritten, u.program.name);
    for (const auto& [start, f] : u.functions) s += names_of(u, start) + fmt::format("SPU_FUNC({});\n", f.name);
    return s;
}
}  // namespace

bool write_files(Unit& u, std::string* error) {
    std::error_code failed;
    std::filesystem::create_directories(u.options.out, failed);
    if (failed) {
        if (error) *error = "cannot make the folder " + u.options.out.string();
        return false;
    }
    const auto path = [&](const std::string& rest) { return u.options.out / (u.program.name + rest); };
    const std::vector<std::string> code = code_texts(u);
    for (size_t n = 0; n < code.size(); ++n) if (!write(path(fmt::format(".{}.cpp", n)), code[n], error)) return false;
    for (size_t n = code.size(); std::filesystem::remove(path(fmt::format(".{}.cpp", n)), failed); ++n) {}         // of a run with more files
    return write(path(".image.cpp"), image_text(u), error) && write(path(".h"), header_text(u), error);
}

}  // namespace nue::legacy::cell_spu::tool
