// program.txt: one thing per line, the kind first, numbers in hexadecimal, a name last because it may hold spaces ("-": none). image.bin: the bytes of the segments,
// one after the other, in the order of their lines. The shape is that of src/legacy/ppc/runtime/program.cpp.
#include "nue_legacy/arm/program.hpp"

#include <cstdio>
#include <fstream>
#include <sstream>

namespace nue::legacy::arm {
namespace {
constexpr const char* kIsas[] = {"a64", "v4t", "v5te", "v6k", "v8a32"};
constexpr const char* kHeader = "nue-arm-program 1";
bool give(std::string* error, const std::string& text) { if (error) *error = text; return false; }

std::string rest(std::istringstream& line) {
    std::string s;
    std::getline(line >> std::ws, s);
    if (!s.empty() && s.back() == '\r') s.pop_back();
    return s == "-" ? std::string() : s;
}
std::string shown(const std::string& s) { return s.empty() ? std::string("-") : s; }
}  // namespace

const char* isa_name(Isa isa) { return uint32_t(isa) < std::size(kIsas) ? kIsas[uint32_t(isa)] : "?"; }

const Segment* Program::find(uint64_t address) const {
    for (const Segment& s : segments) if (address - s.address < s.size) return &s;
    return nullptr;
}
std::span<const uint8_t> Program::bytes(uint64_t address, uint64_t count) const {
    const Segment* s = find(address);
    if (!s || address - s->address > s->bytes.size() || s->bytes.size() - (address - s->address) < count) return {};
    return {s->bytes.data() + (address - s->address), size_t(count)};
}

uint64_t code_hash(const Program& program) {                    // FNV-1a over addresses and bytes
    uint64_t h = 0xCBF29CE484222325ull;
    const auto add = [&](uint8_t b) { h = (h ^ b) * 0x100000001B3ull; };
    for (const Segment& s : program.segments) {
        if (!s.execute) continue;
        for (int i = 0; i < 8; ++i) add(uint8_t(s.address >> (8 * i)));
        for (const uint8_t b : s.bytes) add(b);
    }
    return h;
}

bool save(const Program& p, const std::filesystem::path& folder, std::string* error) {
    std::error_code code;
    std::filesystem::create_directories(folder, code);
    std::ostringstream text;
    text << kHeader << '\n' << std::hex;
    text << "isa " << isa_name(p.isa) << "\nname " << p.name << "\nrelocatable " << int(p.relocatable) << "\nprocessor " << p.processor << "\noverlay "
         << (p.overlay < 0 ? std::string("-") : std::to_string(p.overlay)) << "\nentry " << p.entry << "\neh_frame_header " << p.eh_frame_header << "\nid ";
    for (const uint8_t b : p.id) { char two[3]; std::snprintf(two, sizeof two, "%02x", b); text << two; }
    text << (p.id.empty() ? "-\n" : "\n");
    for (const Segment& s : p.segments)
        text << "segment " << s.address << ' ' << s.size << ' ' << s.bytes.size() << ' ' << (s.execute ? 'x' : '-') << (s.write ? 'w' : '-') << ' ' << s.stored_at << ' ' << shown(s.name) << '\n';
    for (const Function& f : p.functions) text << (f.guess ? "guess " : "function ") << f.address << ' ' << f.size << ' ' << shown(f.name) << '\n';
    for (const Import& i : p.imports) text << "import " << i.slot << ' ' << (i.data ? 'd' : 'c') << (i.weak ? 'w' : '-') << ' ' << shown(i.library) << ' ' << shown(i.name) << '\n';
    for (const Pointer& x : p.pointers) text << "pointer " << x.at << ' ' << x.target << '\n';
    for (const Range& r : p.data) text << "data " << r.address << ' ' << r.size << ' ' << shown(r.note) << '\n';

    std::ofstream image(folder / "image.bin", std::ios::binary);
    for (const Segment& s : p.segments) image.write(reinterpret_cast<const char*>(s.bytes.data()), std::streamsize(s.bytes.size()));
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
        const std::string where = "program.txt, line " + std::to_string(number);
        if (kind == "isa") {
            const std::string isa = rest(line);
            bool known = false;
            for (size_t i = 0; i < std::size(kIsas); ++i) if (isa == kIsas[i]) { p.isa = Isa(i); known = true; }
            if (!known) return give(error, where + ": unknown processor " + isa);
            continue;
        }
        if (kind == "name") { p.name = rest(line); continue; }
        if (kind == "overlay") { const std::string n = rest(line); p.overlay = n.empty() ? -1 : std::stoi(n); continue; }
        if (kind == "id") {
            const std::string digits = rest(line);
            for (size_t i = 0; i + 1 < digits.size(); i += 2) p.id.push_back(uint8_t(std::stoul(digits.substr(i, 2), nullptr, 16)));
            continue;
        }
        if (kind == "relocatable") { int v = 0; line >> v; p.relocatable = v != 0; }
        else if (kind == "processor") line >> p.processor;
        else if (kind == "entry") line >> p.entry;
        else if (kind == "eh_frame_header") line >> p.eh_frame_header;
        else if (kind == "segment") {
            Segment s;
            uint64_t bytes = 0;
            std::string flags;
            line >> s.address >> s.size >> bytes >> flags >> s.stored_at;
            if (!line) return give(error, where + " is damaged");
            s.name = rest(line);
            s.execute = flags.find('x') != std::string::npos;
            s.write = flags.find('w') != std::string::npos;
            if (bytes > s.size) return give(error, where + ": more bytes than memory");
            s.bytes.resize(size_t(bytes));
            image.read(reinterpret_cast<char*>(s.bytes.data()), std::streamsize(bytes));
            if (uint64_t(image.gcount()) != bytes) return give(error, "image.bin is shorter than its segments");
            p.segments.push_back(std::move(s));
            continue;
        } else if (kind == "function" || kind == "guess") {
            Function f;
            f.guess = kind == "guess";
            line >> f.address >> f.size;
            if (!line) return give(error, where + " is damaged");
            f.name = rest(line);
            p.functions.push_back(std::move(f));
            continue;
        } else if (kind == "import") {
            Import i;
            std::string flags;
            line >> i.slot >> flags >> i.library;
            if (!line) return give(error, where + " is damaged");
            if (i.library == "-") i.library.clear();
            i.data = flags.find('d') != std::string::npos;
            i.weak = flags.find('w') != std::string::npos;
            i.name = rest(line);
            p.imports.push_back(std::move(i));
            continue;
        } else if (kind == "pointer") { Pointer x; line >> x.at >> x.target; p.pointers.push_back(x); }
        else if (kind == "data") {
            Range r;
            line >> r.address >> r.size;
            if (!line) return give(error, where + " is damaged");
            r.note = rest(line);
            p.data.push_back(std::move(r));
            continue;
        } else return give(error, where + ": unknown word " + kind);
        if (line.fail()) return give(error, where + " is damaged");
    }
    return true;
}

}  // namespace nue::legacy::arm
