// Recompiles the programs of FEX's suite `unittests/32Bit_ASM`:
//
//   fex_make <folder> <files> <the suite>       <folder>/list.txt: a number and a source in each line; <folder>/asm/<number>.bin: what nasm made of it
//
// What a program has to end with stands in its source as JSON between `%ifdef CONFIG` and `%endif`.
#include "recomp/unit.hpp"

#include <fmt/format.h>

#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <memory>
#include <sstream>

namespace x86 = nue::legacy::x86;
namespace tool = nue::legacy::x86::tool;

namespace {

[[noreturn]] void fail(const std::string& why) { std::fprintf(stderr, "fex_make: %s\n", why.c_str()); std::exit(1); }
std::string read_file(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) fail("cannot read " + path.string());
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}
void write_file(const std::filesystem::path& path, const std::string& text) {
    std::ofstream out(path, std::ios::binary);
    out << text;
    out.close();
    if (!out) fail("cannot write " + path.string());
}

// As much of JSON as the suite has: objects, lists, strings. A number may stand without quotes.
struct Json {
    std::string text;
    std::vector<Json> items;                                            // of a list or of an object
    std::vector<std::string> names;                                     // of an object: one for each item
    const Json* find(const std::string& name) const { for (size_t n = 0; n < names.size(); ++n) if (names[n] == name) return &items[n]; return nullptr; }
};
class Reader {
public:
    explicit Reader(const std::string& text) : text_(text) {}
    Json value() {
        Json j;
        switch (peek()) {
        case '{':
            ++at_;
            while (peek() != '}') {
                j.names.push_back(string());
                expect(':');
                j.items.push_back(value());
                if (peek() == ',') ++at_;
            }
            ++at_;
            break;
        case '[':
            ++at_;
            while (peek() != ']') { j.items.push_back(value()); if (peek() == ',') ++at_; }
            ++at_;
            break;
        case '"': j.text = string(); break;
        default: while (at_ < text_.size() && std::isalnum(static_cast<unsigned char>(text_[at_]))) j.text += text_[at_++]; if (j.text.empty()) fail("no JSON: " + text_.substr(at_, 40));
        }
        return j;
    }

private:
    const std::string& text_;
    size_t at_ = 0;
    char peek() {
        while (at_ < text_.size() && std::isspace(static_cast<unsigned char>(text_[at_]))) ++at_;
        if (at_ >= text_.size()) fail("JSON that ends too early");
        return text_[at_];
    }
    void expect(char c) { if (peek() != c) fail(std::string("no ") + c + " in JSON"); ++at_; }
    std::string string() {
        expect('"');
        const size_t end = text_.find('"', at_);
        if (end == std::string::npos) fail("a string that does not end");
        std::string s = text_.substr(at_, end - at_);
        at_ = end + 1;
        if (s.rfind("0x", 0) == 0) std::erase(s, '_');                   // 0xFFFF_0003
        return s;
    }
};

// What this recompiler does not do, or the model says is otherwise, by the source.
const char* left_out(const std::string& name) {
    static const struct { const char* name; const char* why; } kList[] = {
        {"Primary/Primary_E8.asm", "writes code and calls it"}, {"Primary/Primary_E8_2.asm", "writes code and calls it"}, {"Primary/Primary_E9.asm", "writes code and jumps to it"},
        {"Primary/Primary_E9_2.asm", "writes code and jumps to it"}, {"TwoByte/0F_82.asm", "writes code and jumps to it"}, {"TwoByte/0F_82_2.asm", "writes code and jumps to it"},
        {"Primary/Pop_Segments.asm", "selectors of Linux"}, {"Primary/Push_Segments.asm", "selectors of Linux"}, {"Primary/Primary_8C.asm", "selectors of Linux"},
        {"Primary/Primary_8C_2.asm", "selectors of Linux"}, {"Primary/Primary_CF.asm", "iret"}, {"FEX_bugs/InlineSyscall.asm", "a system call of Linux"},
        {"FEX_bugs/x87_FIP.asm", "the address of the last x87 instruction, which the model does not keep"}, {"FEX_bugs/x87_FIP_reduced.asm", "the address of the last x87 instruction, which the model does not keep"},
        {"FEX_bugs/fsave_finit_ip.asm", "the address of the last x87 instruction, which the model does not keep"}, {"FEX_bugs/fsave_rstore_ip.asm", "the address of the last x87 instruction, which the model does not keep"},
        {"FEX_bugs/fxsave_rstore_ip.asm", "the address of the last x87 instruction, which the model does not keep"}, {"PrimaryGroup/5_FF_02_3.asm", "writes code and calls it"},
        {"FEX_bugs/rep_lods_bug.asm", "clears IF with popfd: nothing happens in ring 3, and in ring 0, where the console runs its programs, it is cleared"},
        {"Secondary/06_XX_00.asm", "the descriptor tables of Linux"}, {"Secondary/07_XX_00.asm", "the descriptor tables of Linux"}, {"Secondary/07_XX_04.asm", "the machine status word of Linux"},
        {"X87/D9_F5.asm", "operands with 64 bits of significand, of which the model keeps 53"}, {"X87/D9_F9.asm", "an argument that fyl2xp1 is not defined for"},
    };
    for (const auto& e : kList) if (name == e.name) return e.why;
    return nullptr;
}

std::string values_of(const Json& config, int& count) {
    static constexpr const char* kNames[] = {"RAX", "RCX", "RDX", "RBX", "RSP", "RBP", "RSI", "RDI"};
    const Json* const registers = config.find("RegData");
    std::string s;
    count = 0;
    if (!registers) return s;
    for (size_t at = 0; at < registers->names.size(); ++at) {
        const std::string& key = registers->names[at];
        const Json& value = registers->items[at];
        char kind = 0;
        int n = -1;
        for (int k = 0; k < 8; ++k) if (key == kNames[k]) { kind = 'r'; n = k; }
        if (key.rfind("XMM", 0) == 0) { kind = 'x'; n = std::atoi(key.c_str() + 3); }
        else if (key.rfind("MM", 0) == 0) { kind = 'm'; n = std::atoi(key.c_str() + 2); }
        if (n < 0 || n > 7) fail("a register " + key);
        const std::vector<Json> parts = value.items.empty() ? std::vector<Json>{value} : value.items;
        const uint64_t lo = std::strtoull(parts[0].text.c_str(), nullptr, 0), hi = parts.size() > 1 ? std::strtoull(parts[1].text.c_str(), nullptr, 0) : 0;
        s += fmt::format("{{'{}', {}, 0x{:X}ull, 0x{:X}ull, {}}}, ", kind, n, lo, hi, parts.size() > 1);
        ++count;
    }
    return s;
}

std::string memory_of(const Json& config, int& count) {
    std::string s;
    count = 0;
    if (const Json* const regions = config.find("MemoryRegions"))
        for (size_t n = 0; n < regions->names.size(); ++n, ++count) s += fmt::format("{{0x{:X}u, {}u, false, 0}}, ", std::strtoul(regions->names[n].c_str(), nullptr, 0), std::strtoul(regions->items[n].text.c_str(), nullptr, 0));
    if (const Json* const data = config.find("MemoryData"))
        for (size_t n = 0; n < data->names.size(); ++n, ++count) {
            const std::string& digits = data->items[n].text;
            s += fmt::format("{{0x{:X}u, {}u, true, 0x{:X}ull}}, ", std::strtoul(data->names[n].c_str(), nullptr, 0), (digits.size() - 1) / 2, std::strtoull(digits.c_str(), nullptr, 0));
        }
    return s;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 4) fail("<folder> <files> <the suite>");
    const std::filesystem::path folder = argv[1], suite = argv[3];
    const int files = std::atoi(argv[2]);
    std::vector<std::string> code(size_t(files), "// Written by fex_make: programs of FEX, recompiled.\n");
    std::string tests = "// Written by fex_make.\n#include \"fex.hpp\"\n\n", table, declarations;
    std::istringstream list(read_file(folder / "list.txt"));
    int count = 0, out = 0;
    for (std::string line; std::getline(list, line);) {
        const size_t space = line.find(' ');
        if (space == std::string::npos) continue;
        const int index = std::atoi(line.c_str());
        const std::string name = line.substr(space + 1), source = read_file(suite / name), id = "fex" + std::to_string(index);
        const size_t begin = source.find("%ifdef CONFIG"), end = source.find("%endif", begin);
        if (begin == std::string::npos || end == std::string::npos) fail(name + " has no configuration");
        const std::string json = source.substr(begin + 13, end - begin - 13);
        const Json config = Reader(json).value();
        std::string why = left_out(name) ? left_out(name) : "";

        const std::string binary = read_file(folder / "asm" / (std::to_string(index) + ".bin"));
        tool::Unit unit;
        unit.program.name = id;
        unit.program.entry = 0x10000;
        unit.program.sections.push_back({".text", 0x10000, uint32_t(binary.size()), true, true, std::vector<uint8_t>(binary.begin(), binary.end())});
        unit.options.out = folder / id;
        unit.options.allow_unresolved = true;
        unit.options.comments = true;
        unit.options.gaps = false;                                      // data follows the code
        unit.decoder = std::make_unique<tool::Decoder>(unit.program);
        std::string error;
        tool::find_functions(unit);
        if (!tool::write_files(unit, &error)) fail(error);
        if (why.empty() && !unit.problems.empty()) why = unit.problems.front();
        for (char& c : why) if (c == '"' || c == '\\') c = '\'';

        // Each module has a table called kFunctions.
        code[size_t(index % files)] += fmt::format("#define kFunctions kFunctions{0}\n#include \"{1}/{1}.0.cpp\"\n#include \"{1}/{1}.module.cpp\"\n#undef kFunctions\n", index, id);
        int values = 0;
        const std::string text = values_of(config, values);
        int memories = 0;
        const std::string memory = memory_of(config, memories);
        if (memories) declarations += fmt::format("static const FexMemory kMemory{}[] = {{{}}};\n", index, memory);
        declarations += fmt::format("extern const nue::legacy::x86::X86Module {}_module;\n", id);
        if (values) declarations += fmt::format("static const FexValue kValues{}[] = {{{}}};\n", index, text);
        const auto list_of = [&](const char* what, int n) { return n ? what + std::to_string(index) : std::string("nullptr"); };
        table += fmt::format("    {{{}, \"{}\", &{}_module, {}, {}, {}, {}, {}}},\n", index, name, id, why.empty() ? "nullptr" : "\"" + why + "\"", list_of("kValues", values), values, list_of("kMemory", memories), memories);
        ++count;
        out += !why.empty();
    }
    for (int n = 0; n < files; ++n) write_file(folder / ("fex." + std::to_string(n) + ".cpp"), code[size_t(n)]);
    write_file(folder / "fex.tests.cpp", tests + declarations + "\nconst FexTest kFexTests[] = {\n" + table + "};\nconst int kFexTestCount = " + std::to_string(count) + ";\n");
    std::printf("fex: %d programs, %d of them left out\n", count, out);
    return count ? 0 : 1;
}
