// Writes the cases of one suite and the C++ that the recompiler makes of them:
//
//   nue_x86_insn_driver <suite> <folder>
//
//   <folder>/<suite>.vec        for the oracle and for the test (record.hpp)
//   <folder>/whole/ whole.<n>.cpp    every flag after every instruction (live_flags = false)
//   <folder>/live/ live.<n>.cpp      as games are translated. Without functions while live_flags changes nothing: then the first pass has said it all
//
// The program goes through the tool as a game does: decoder, functions, translation, files. An instruction that the emitter does not know ends the build here.
#include "forms.hpp"

#include "recomp/unit.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>

using namespace insn;
namespace x86 = nue::legacy::x86;
namespace tool = nue::legacy::x86::tool;

namespace {

constexpr unsigned kFiles = NUE_X86_INSN_FILES;
const struct { const char* name; Suite suite; } kSuites[] = {{"integer", Suite::Integer}, {"string", Suite::String}, {"x87", Suite::X87}, {"mmx", Suite::Mmx}, {"sse", Suite::Sse}, {"sequences", Suite::Sequences}};

[[noreturn]] void fail(const std::string& why) {
    std::fprintf(stderr, "%s\n", why.c_str());
    std::exit(1);
}
std::string read_text(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    std::stringstream s;
    s << in.rdbuf();
    return s.str();
}
void write_text(const std::filesystem::path& path, const std::string& text) {
    if (std::filesystem::exists(path) && read_text(path) == text) return;
    std::ofstream out(path, std::ios::binary);
    out << text;
    out.close();
    if (!out) fail("cannot write " + path.string());
}

void make_forms(Forms& forms) {
    if (forms.suite != Suite::Sequences) {
        sweep(forms);
        add_extra(forms);
        return;
    }
    add_conditions(forms);
    add_flag_chains(forms);
    add_control(forms);
    add_x87_sequences(forms);
    add_media_sequences(forms);
}

// One behind the other, each at a multiple of 16, and what the tool has to know of them: where functions begin and how long they are.
void place(Forms& forms, Bytes& code, std::map<uint32_t, uint32_t>& functions) {
    for (Form& f : forms.all) {
        while (code.size() % 16) code.push_back(0xCC);
        const uint32_t at = kCode + uint32_t(code.size());
        f.how.address = at;
        f.how.exit = at + f.exit;
        functions[at] = f.exit + 2;
        for (const Inner& i : f.functions) functions[at + i.offset] = i.size;
        code.insert(code.end(), f.bytes.begin(), f.bytes.end());
        code.insert(code.end(), 8, 0xCC);                               // the jump of the oracle is longer than nop, ret
    }
}

void translate(const std::filesystem::path& folder, const char* name, const Bytes& code, const std::map<uint32_t, uint32_t>& functions, bool live) {
    tool::Unit unit;
    unit.program.name = name;
    unit.program.entry = kCode;
    unit.program.sections.push_back({".text", kCode, uint32_t(code.size()), true, false, code});
    unit.options.out = folder / name;
    unit.options.files = kFiles;
    unit.options.high = 0xF0000000;                                     // as for the console: memory through a register asks whether it is hardware
    unit.options.functions = functions;
    unit.options.pointers = unit.options.gaps = false;
    unit.options.comments = true;
    // The comparison reads the flags behind the last instruction, as a caller would that nobody sees. An option that lets them die at a ret has to be off here.
    unit.options.live_flags = live;
    unit.decoder = std::make_unique<tool::Decoder>(unit.program);
    std::string error;
    tool::find_functions(unit);
    if (!tool::write_files(unit, &error)) fail(error);
    for (const std::string& p : unit.problems) std::fprintf(stderr, "%s\n", p.c_str());
    if (!unit.problems.empty()) fail(std::to_string(unit.problems.size()) + " instructions are not translated");
    for (const auto& [address, size] : functions) if (!unit.function_at(address)) fail("a case has become no function");
}

// Two translations that say the same: the second becomes a module without functions.
bool drop_if_equal(const std::filesystem::path& folder, const std::string& first, const std::string& second) {
    const auto renamed = [&](std::string text) {
        for (size_t at = 0; (at = text.find(second, at)) != std::string::npos; at += first.size()) text.replace(at, second.size(), first);
        return text;
    };
    for (unsigned n = 0; n < kFiles; ++n) {
        const std::string tail = "." + std::to_string(n) + ".cpp";
        if (read_text(folder / first / (first + tail)) != renamed(read_text(folder / second / (second + tail)))) return false;
    }
    for (unsigned n = 0; n < kFiles; ++n) write_text(folder / second / (second + "." + std::to_string(n) + ".cpp"), "// The same as " + first + ": live_flags changes nothing in this suite.\n");
    write_text(folder / second / (second + ".module.cpp"), "#include \"" + second + ".h\"\n\nextern const X86Module " + second + "_module;\nconst X86Module " + second + "_module = {kX86CodeVersion, \"" + second + "\", 0, 0, nullptr, 0u};\n");
    return true;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 3) fail("nue_x86_insn_driver <suite> <folder>");
    const std::filesystem::path folder = argv[2];
    std::filesystem::create_directories(folder);
    for (const auto& s : kSuites) {
        if (std::strcmp(s.name, argv[1]) != 0) continue;
        Forms forms(s.suite);
        make_forms(forms);
        Bytes code;
        std::map<uint32_t, uint32_t> functions;
        place(forms, code, functions);
        translate(folder, "whole", code, functions, false);
        translate(folder, "live", code, functions, true);
        const bool equal = drop_if_equal(folder, "whole", "live");

        std::ofstream out(folder / (std::string(s.name) + ".vec"), std::ios::binary);
        const Header header = {kVectorsMagic, kVersion, uint32_t(forms.all.size()), uint32_t(code.size())};
        out.write(reinterpret_cast<const char*>(&header), sizeof(header));
        for (const Form& f : forms.all) out.write(reinterpret_cast<const char*>(&f.how), sizeof(Case));
        out.write(reinterpret_cast<const char*>(code.data()), std::streamsize(code.size()));
        out.close();
        if (!out) fail("cannot write the vectors");
        std::printf("%s: %zu cases, %zu bytes of code%s\n", s.name, forms.all.size(), code.size(), equal ? "" : ", twice: with live flags");
        return 0;
    }
    fail(std::string("no suite ") + argv[1]);
}
