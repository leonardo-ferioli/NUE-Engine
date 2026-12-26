// program.txt: one thing per line, the kind first, numbers in hexadecimal, a name last because it may hold spaces. image.bin: the bytes of the sections, one
// after the other, in the order of their lines.
#include "nue_legacy/ppc/program.hpp"

#include <cstdio>
#include <fstream>
#include <sstream>

namespace nue::legacy::ppc {
namespace {
constexpr const char* kCpus[] = {"cell", "gekko", "broadway", "espresso"};
constexpr const char* kHeader = "nue-ppc-program 1";
bool give(std::string* error, const std::string& text) { if (error) *error = text; return false; }

std::string rest(std::istringstream& line) {
    std::string s;
    std::getline(line >> std::ws, s);
    if (!s.empty() && s.back() == '\r') s.pop_back();
    return s == "-" ? std::string() : s;
}
}  // namespace

const Section* Program::find(uint32_t address) const {
    for (const Section& s : sections) if (address - s.address < s.size) return &s;
    return nullptr;
}
std::span<const uint8_t> Program::bytes(uint32_t address, uint32_t count) const {
    const Section* s = find(address);
    if (!s || address - s->address > s->bytes.size() || s->bytes.size() - (address - s->address) < count) return {};
    return {s->bytes.data() + (address - s->address), count};
}

uint64_t code_hash(const Program& program) {                    // FNV-1a over addresses and bytes
    uint64_t h = 0xCBF29CE484222325ull;
    const auto add = [&](uint8_t b) { h = (h ^ b) * 0x100000001B3ull; };
    for (const Section& s : program.sections) {
        if (!s.execute) continue;
        for (int i = 0; i < 4; ++i) add(uint8_t(s.address >> (8 * i)));
        for (const uint8_t b : s.bytes) add(b);
    }
    return h;
}

bool save(const Program& p, const std::filesystem::path& folder, std::string* error) {
    std::error_code code;
    std::filesystem::create_directories(folder, code);
    std::ostringstream text;
    text << kHeader << '\n' << std::hex;
    text << "cpu " << kCpus[size_t(p.cpu)] << "\nname " << p.name << "\nrelocatable " << int(p.relocatable) << "\nentry " << p.entry << "\nbases " << p.r2 << ' ' << p.r13 << '\n';
    const auto name = [](const std::string& s) { return s.empty() ? std::string("-") : s; };
    for (const Section& s : p.sections) text << "section " << s.address << ' ' << s.size << ' ' << s.bytes.size() << ' ' << (s.execute ? 'x' : '-') << (s.write ? 'w' : '-') << ' ' << name(s.name) << '\n';
    for (const FunctionSeed& f : p.functions) text << "function " << f.section << ' ' << f.address << ' ' << f.size << ' ' << name(f.name) << '\n';
    for (const Import& i : p.imports) text << "import " << i.address << ' ' << i.id << ' ' << (i.data ? "data" : "code") << ' ' << name(i.library) << ' ' << name(i.name) << '\n';
    for (const Target& t : p.targets) text << "target " << t.section << ' ' << t.at << ' ' << t.type << ' ' << t.target_section << ' ' << t.target << '\n';
    for (const CodePointer& c : p.pointers) text << "pointer " << c.section << ' ' << c.at << ' ' << c.target_section << ' ' << c.target << '\n';

    std::ofstream image(folder / "image.bin", std::ios::binary);
    for (const Section& s : p.sections) image.write(reinterpret_cast<const char*>(s.bytes.data()), std::streamsize(s.bytes.size()));
    std::ofstream out(folder / "program.txt", std::ios::binary);
    out << text.str();
    image.close();
    out.close();
    return (image && out) || give(error, "cannot write to " + folder.string());
}

bool load(const std::filesystem::path& folder, Program& p, std::string* error) {
    p = Program();
    std::ifstream in(folder / "program.txt", std::ios::binary);
    std::ifstream image(folder / "image.bin", std::ios::binary);
    if (!in || !image) return give(error, "there is no program in " + folder.string());
    std::string text;
    std::getline(in, text);
    if (!text.empty() && text.back() == '\r') text.pop_back();
    if (text != kHeader) return give(error, "program.txt is not of this version: write it again with the console's loader tool");
    for (size_t number = 2; std::getline(in, text); ++number) {
        std::istringstream line(text);
        line >> std::hex;
        std::string kind;
        if (!(line >> kind)) continue;
        if (kind == "cpu") {
            std::string cpu;
            line >> cpu;
            bool known = false;
            for (size_t i = 0; i < std::size(kCpus); ++i) if (cpu == kCpus[i]) { p.cpu = Cpu(i); known = true; }
            if (!known) return give(error, "unknown processor " + cpu);
        } else if (kind == "name") p.name = rest(line);
        else if (kind == "relocatable") { int v = 0; line >> v; p.relocatable = v != 0; }
        else if (kind == "entry") line >> p.entry;
        else if (kind == "bases") line >> p.r2 >> p.r13;
        else if (kind == "section") {
            Section s;
            size_t bytes = 0;
            std::string flags;
            line >> s.address >> s.size >> bytes >> flags;
            s.name = rest(line);
            s.execute = flags.find('x') != std::string::npos;
            s.write = flags.find('w') != std::string::npos;
            if (bytes > s.size) return give(error, "program.txt, line " + std::to_string(number) + ": more bytes than memory");
            s.bytes.resize(bytes);
            image.read(reinterpret_cast<char*>(s.bytes.data()), std::streamsize(bytes));
            if (size_t(image.gcount()) != bytes) return give(error, "image.bin is shorter than its sections");
            p.sections.push_back(std::move(s));
            line.clear();
        } else if (kind == "function") { FunctionSeed f; line >> f.section >> f.address >> f.size; if (!line) return give(error, "program.txt, line " + std::to_string(number)); f.name = rest(line); p.functions.push_back(std::move(f)); line.clear(); }
        else if (kind == "import") {
            Import i;
            std::string what;
            line >> i.address >> i.id >> what >> i.library;
            if (!line) return give(error, "program.txt, line " + std::to_string(number));
            if (i.library == "-") i.library.clear();
            i.data = what == "data";
            i.name = rest(line);
            p.imports.push_back(std::move(i));
            line.clear();
        } else if (kind == "target") { Target t; line >> t.section >> t.at >> t.type >> t.target_section >> t.target; p.targets.push_back(t); }
        else if (kind == "pointer") { CodePointer c; line >> c.section >> c.at >> c.target_section >> c.target; p.pointers.push_back(c); }
        else return give(error, "program.txt, line " + std::to_string(number) + ": unknown word " + kind);
        if (line.fail() && !line.eof()) return give(error, "program.txt, line " + std::to_string(number) + " is damaged");
    }
    return true;
}

}  // namespace nue::legacy::ppc
