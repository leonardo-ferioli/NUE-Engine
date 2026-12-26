// program.txt, one line each, in this order:
//
//   nue-x86-program 1
//   name <identifier>
//   entry <address>
//   section <address> <size in memory> <offset in image.bin> <bytes there> <x|-><w|-> <name>
//   import <slot> <function|data> <returns|stays> <name>
//   function <address>
//
// Numbers are hexadecimal without prefix. A name goes to the end of its line.
#include "nue_legacy/x86/program.hpp"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <sstream>

namespace nue::legacy::x86 {
namespace {
bool fail(std::string* error, std::string text) { if (error) *error = std::move(text); return false; }
bool write_file(const std::filesystem::path& path, const char* data, size_t bytes) {
    std::ofstream out(path, std::ios::binary);
    out.write(data, std::streamsize(bytes));
    out.close();
    return bool(out);
}
std::string rest(std::istringstream& line) {
    std::string s;
    std::getline(line >> std::ws, s);
    if (!s.empty() && s.back() == '\r') s.pop_back();
    return s;
}
}  // namespace

const Section* Program::find(uint32_t address) const {
    for (const Section& s : sections) if (address - s.address < s.size) return &s;
    return nullptr;
}
std::span<const uint8_t> Program::bytes(uint32_t address, uint32_t count) const {
    const Section* s = find(address);
    if (!s) return {};
    const uint32_t at = address - s->address;
    if (at > s->bytes.size() || count > s->bytes.size() - at) return {};
    return {s->bytes.data() + at, count};
}

uint64_t code_hash(uint64_t seed, std::span<const uint8_t> bytes) {                // FNV-1a
    uint64_t h = seed ? seed : 0xCBF29CE484222325ull;
    for (const uint8_t b : bytes) h = (h ^ b) * 0x100000001B3ull;
    return h;
}
uint64_t code_hash(const Program& program) {
    std::vector<const Section*> code;
    for (const Section& s : program.sections) if (s.execute) code.push_back(&s);
    std::sort(code.begin(), code.end(), [](const Section* a, const Section* b) { return a->address < b->address; });
    uint64_t h = 0;
    for (const Section* s : code) h = code_hash(h, s->bytes);
    return h;
}

bool save(const Program& p, const std::filesystem::path& folder, std::string* error) {
    std::error_code code;
    std::filesystem::create_directories(folder, code);
    std::ostringstream text;
    text << "nue-x86-program 1\nname " << p.name << '\n' << std::hex << "entry " << p.entry << '\n';
    std::string image;
    for (const Section& s : p.sections) {
        text << "section " << s.address << ' ' << s.size << ' ' << image.size() << ' ' << s.bytes.size() << ' ' << (s.execute ? 'x' : '-') << (s.write ? 'w' : '-') << ' ' << s.name << '\n';
        image.append(reinterpret_cast<const char*>(s.bytes.data()), s.bytes.size());
    }
    for (const ImportSlot& i : p.imports) text << "import " << i.slot << (i.data ? " data " : " function ") << (i.returns ? "returns " : "stays ") << i.name << '\n';
    for (const uint32_t f : p.functions) text << "function " << f << '\n';
    const std::string s = text.str();
    if (!write_file(folder / "program.txt", s.data(), s.size()) || !write_file(folder / "image.bin", image.data(), image.size())) return fail(error, "cannot write to " + folder.string());
    return true;
}

bool load(const std::filesystem::path& folder, Program& p, std::string* error) {
    p = {};
    std::ifstream text(folder / "program.txt", std::ios::binary);
    std::ifstream image_file(folder / "image.bin", std::ios::binary);
    if (!text || !image_file) return fail(error, "no program.txt and image.bin in " + folder.string());
    std::stringstream image_stream;
    image_stream << image_file.rdbuf();
    const std::string image = image_stream.str();
    std::string line;
    if (!std::getline(text, line) || line.rfind("nue-x86-program 1", 0) != 0) return fail(error, folder.string() + ": not a program description of this version");
    for (int number = 2; std::getline(text, line); ++number) {
        std::istringstream in(line);
        std::string what, a, b;
        if (!(in >> what)) continue;
        in >> std::hex;
        bool ok = true;
        if (what == "name") p.name = rest(in);
        else if (what == "entry") ok = bool(in >> p.entry);
        else if (what == "function") { uint32_t f = 0; ok = bool(in >> f); p.functions.push_back(f); }
        else if (what == "import") {
            ImportSlot i;
            ok = bool(in >> i.slot >> a >> b);
            i.data = a == "data";
            i.returns = b != "stays";
            i.name = rest(in);
            p.imports.push_back(std::move(i));
        } else if (what == "section") {
            Section s;
            uint64_t offset = 0, bytes = 0;
            ok = bool(in >> s.address >> s.size >> offset >> bytes >> a) && offset <= image.size() && bytes <= image.size() - offset && bytes <= s.size;
            if (ok) {
                s.execute = a.find('x') != a.npos;
                s.write = a.find('w') != a.npos;
                s.name = rest(in);
                s.bytes.assign(image.begin() + ptrdiff_t(offset), image.begin() + ptrdiff_t(offset + bytes));
                p.sections.push_back(std::move(s));
            }
        } else ok = false;
        if (!ok) return fail(error, (folder / "program.txt").string() + ", line " + std::to_string(number) + ": " + line);
    }
    return true;
}

}  // namespace nue::legacy::x86
