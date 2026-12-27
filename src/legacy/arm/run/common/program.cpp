// program.txt: one thing per line, the kind first, numbers in hexadecimal, a name last because it may hold spaces ("-": none). image.bin: the bytes of the segments,
// one after the other, in the order of their lines. The shape is that of src/legacy/ppc/runtime/program.cpp. A title has a hundred thousand functions and as many pointers,
// so the lines are read where they lie, without a stream for each.
#include "nue_legacy/arm/program.hpp"

#include <algorithm>
#include <charconv>
#include <fstream>
#include <iterator>
#include <string_view>
#include <system_error>

namespace nue::legacy::arm {
namespace {
constexpr const char* kIsas[] = {"a64", "v4t", "v5te", "v6k", "v8a32"};
constexpr std::string_view kHeader = "nue-arm-program 1";
bool give(std::string* error, const std::string& text) { if (error) *error = text; return false; }

// ---- names. What would end a line, or be cut off at an end of the name, is written \xNN; so is a backslash, and the space in a name that something follows.
int digit(char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; }
std::string shown(const std::string& s, bool last = true) {
    if (s.empty()) return "-";
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        const auto c = static_cast<unsigned char>(s[i]);
        const bool edge = c == ' ' && (!last || i == 0 || i + 1 == s.size());
        if (c >= 0x20 && c != 0x7F && c != '\\' && !edge && s != "-") { out += s[i]; continue; }
        out += "\\x";
        out += "0123456789abcdef"[c >> 4];
        out += "0123456789abcdef"[c & 15];
    }
    return out;
}
std::string plain(std::string_view s) {
    if (s == "-") return {};
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        const int high = i + 3 < s.size() && s[i] == '\\' && s[i + 1] == 'x' ? digit(s[i + 2]) : -1, low = high < 0 ? -1 : digit(s[i + 3]);
        if (low < 0) { out += s[i]; continue; }
        out += char(high << 4 | low);
        i += 3;
    }
    return out;
}

// ---- writing
struct Text {
    std::string s;
    Text& operator<<(std::string_view v) { s += v; return *this; }
    Text& operator<<(char c) { s += c; return *this; }
    Text& operator<<(uint64_t v) {
        char digits[16];
        s.append(digits, std::to_chars(digits, digits + sizeof digits, v, 16).ptr);
        return *this;
    }
};

// ---- reading
struct Line {
    const char *at, *end;
    void space() { while (at < end && (*at == ' ' || *at == '\t')) ++at; }
    std::string_view word() {
        space();
        const char* const from = at;
        while (at < end && *at != ' ' && *at != '\t') ++at;
        return {from, size_t(at - from)};
    }
    template <class T> bool number(T& v) {
        const std::string_view w = word();
        const auto [stop, code] = std::from_chars(w.data(), w.data() + w.size(), v, 16);
        return code == std::errc() && stop == w.data() + w.size() && !w.empty();
    }
    // Flags like "xw", "x-", "-w": each letter at its place, or '-'.
    bool flags(char a, char b, bool& has_a, bool& has_b) {
        const std::string_view w = word();
        if (w.size() != 2 || (w[0] != a && w[0] != '-') || (w[1] != b && w[1] != '-')) return false;
        has_a = w[0] == a;
        has_b = w[1] == b;
        return true;
    }
    std::string_view rest() { space(); const std::string_view r{at, size_t(end - at)}; at = end; return r; }
    bool over() { space(); return at == end; }
};
bool read_file(const std::filesystem::path& path, std::string& to) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in) return false;
    const std::streamoff size = in.tellg();
    if (size < 0) return false;
    to.resize(size_t(size));
    in.seekg(0);
    in.read(to.data(), size);
    return in.gcount() == size;
}

struct Loader {
    Program& p;
    const std::string& image;
    size_t used = 0;                                            // of the image
    bool has_isa = false;

    // What is wrong with the line, or nothing.
    std::string take(std::string_view kind, Line& line) {
        const auto check = [&](bool good, const char* what) { return good ? std::string() : std::string(what); };
        if (kind == "function" || kind == "guess") {
            Function f;
            f.guess = kind == "guess";
            if (!line.number(f.address) || !line.number(f.size)) return "not an address and a size";
            f.name = plain(line.rest());
            p.functions.push_back(std::move(f));
            return {};
        }
        if (kind == "pointer") {
            Pointer x;
            if (!line.number(x.at) || !line.number(x.target) || !line.over()) return "not two addresses";
            p.pointers.push_back(x);
            return {};
        }
        if (kind == "data") {
            Range r;
            if (!line.number(r.address) || !line.number(r.size)) return "not an address and a size";
            r.note = plain(line.rest());
            p.data.push_back(std::move(r));
            return {};
        }
        if (kind == "import") {
            Import i;
            const bool slot = line.number(i.slot);
            const std::string_view flags = line.word(), library = line.word();
            if (!slot || flags.size() != 2 || library.empty() || (flags[0] != 'c' && flags[0] != 'd') || (flags[1] != 'w' && flags[1] != '-')) return "not a slot, two flags, a library and a name";
            i.data = flags[0] == 'd';
            i.weak = flags[1] == 'w';
            i.library = plain(library);
            i.name = plain(line.rest());
            p.imports.push_back(std::move(i));
            return {};
        }
        if (kind == "segment") return segment(line);
        if (kind == "isa") {
            const std::string_view isa = line.rest();
            for (size_t i = 0; i < std::size(kIsas); ++i) if (isa == kIsas[i]) { p.isa = Isa(i); has_isa = true; return {}; }
            return "unknown processor " + std::string(isa);
        }
        if (kind == "name") { p.name = plain(line.rest()); return check(!p.name.empty(), "the program has no name"); }
        if (kind == "relocatable") {
            uint32_t v = 0;
            const bool good = line.number(v) && v < 2 && line.over();
            p.relocatable = v != 0;
            return check(good, "neither 0 nor 1");
        }
        if (kind == "processor") return check(line.number(p.processor) && line.over(), "not a number");
        if (kind == "entry") return check(line.number(p.entry) && line.over(), "not an address");
        if (kind == "eh_frame_header") return check(line.number(p.eh_frame_header) && line.over(), "not an address");
        if (kind == "overlay") {                                // in decimal, as the console's tools count them
            const std::string_view n = line.rest();
            p.overlay = -1;
            if (n == "-") return {};
            const auto [stop, code] = std::from_chars(n.data(), n.data() + n.size(), p.overlay);
            return check(code == std::errc() && stop == n.data() + n.size() && p.overlay >= 0, "not the number of an overlay");
        }
        if (kind == "id") {
            const std::string_view digits = line.rest();
            if (digits == "-") return {};
            for (size_t i = 0; i < digits.size(); i += 2) {
                const int high = digit(digits[i]), low = i + 1 < digits.size() ? digit(digits[i + 1]) : -1;
                if (high < 0 || low < 0) return "not pairs of hexadecimal digits";
                p.id.push_back(uint8_t(high << 4 | low));
            }
            return {};
        }
        return "unknown word " + std::string(kind);
    }
    std::string segment(Line& line) {
        Segment s;
        uint64_t bytes = 0;
        if (!line.number(s.address) || !line.number(s.size) || !line.number(bytes) || !line.flags('x', 'w', s.execute, s.write) || !line.number(s.stored_at))
            return "not an address, two sizes, flags and where it is stored";
        s.name = plain(line.rest());
        if (bytes > s.size) return "more bytes than memory";
        const uint64_t limit = !has_isa || p.isa == Isa::A64 ? ~uint64_t(0) : uint64_t(1) << 32;
        if (s.address > limit || s.size > limit - s.address) return "the segment ends outside the processor's memory";
        if (bytes > image.size() - used) return "image.bin ends inside this segment";
        const auto* const from = reinterpret_cast<const uint8_t*>(image.data()) + used;
        s.bytes.assign(from, from + size_t(bytes));
        used += size_t(bytes);
        p.segments.push_back(std::move(s));
        return {};
    }
};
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

uint64_t code_hash(const Program& program) {                    // FNV-1a over the address (eight bytes, the lowest first) and the bytes of each segment, in their order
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
    if (code) return give(error, "cannot make the folder " + folder.string() + ": " + code.message());
    Text t;
    t << kHeader << "\nisa " << isa_name(p.isa) << "\nname " << shown(p.name) << "\nrelocatable " << uint64_t(p.relocatable) << "\nprocessor " << uint64_t(p.processor) << "\noverlay "
      << (p.overlay < 0 ? std::string("-") : std::to_string(p.overlay)) << "\nentry " << p.entry << "\neh_frame_header " << p.eh_frame_header << "\nid ";
    for (const uint8_t b : p.id) t << "0123456789abcdef"[b >> 4] << "0123456789abcdef"[b & 15];
    t << (p.id.empty() ? "-\n" : "\n");
    for (const Segment& s : p.segments)
        t << "segment " << s.address << ' ' << s.size << ' ' << uint64_t(s.bytes.size()) << ' ' << (s.execute ? 'x' : '-') << (s.write ? 'w' : '-') << ' ' << s.stored_at << ' ' << shown(s.name) << '\n';
    for (const Function& f : p.functions) t << (f.guess ? "guess " : "function ") << f.address << ' ' << f.size << ' ' << shown(f.name) << '\n';
    for (const Import& i : p.imports) t << "import " << i.slot << ' ' << (i.data ? 'd' : 'c') << (i.weak ? 'w' : '-') << ' ' << shown(i.library, false) << ' ' << shown(i.name) << '\n';
    for (const Pointer& x : p.pointers) t << "pointer " << x.at << ' ' << x.target << '\n';
    for (const Range& r : p.data) t << "data " << r.address << ' ' << r.size << ' ' << shown(r.note) << '\n';

    const std::filesystem::path image_path = folder / "image.bin", text_path = folder / "program.txt";
    std::ofstream image(image_path, std::ios::binary);
    for (const Segment& s : p.segments) image.write(reinterpret_cast<const char*>(s.bytes.data()), std::streamsize(s.bytes.size()));
    image.close();
    if (!image) return give(error, "cannot write " + image_path.string());
    std::ofstream out(text_path, std::ios::binary);
    out.write(t.s.data(), std::streamsize(t.s.size()));
    out.close();
    return out ? true : give(error, "cannot write " + text_path.string());
}

bool load(const std::filesystem::path& folder, Program& p, std::string* error) {
    p = Program();
    const std::string path = (folder / "program.txt").string();
    std::string text, image;
    if (!read_file(folder / "program.txt", text)) return give(error, "there is no program in " + folder.string() + ": cannot read " + path);
    if (!read_file(folder / "image.bin", image)) return give(error, "there is no program in " + folder.string() + ": cannot read " + (folder / "image.bin").string());
    Loader loader{p, image};
    size_t number = 0;
    for (const char *at = text.data(), *const last = at + text.size(); at < last;) {
        const std::string_view left(at, size_t(last - at));
        const size_t length = std::min(left.find('\n'), left.size());
        Line line{at, at + length};
        at += length + 1;
        ++number;
        if (line.end > line.at && line.end[-1] == '\r') --line.end;
        if (number == 1) {
            if (std::string_view(line.at, size_t(line.end - line.at)) != kHeader) return give(error, path + ":1: not of this version: write it again with the console's loader tool");
            continue;
        }
        const std::string_view kind = line.word();
        if (kind.empty()) continue;
        if (const std::string wrong = loader.take(kind, line); !wrong.empty()) return give(error, path + ":" + std::to_string(number) + ": " + std::string(kind) + ": " + wrong);
    }
    if (number == 0) return give(error, path + ": empty");
    if (!loader.has_isa) return give(error, path + ": no line `isa` says for which processor this is");
    if (loader.used != image.size()) return give(error, (folder / "image.bin").string() + ": " + std::to_string(image.size() - loader.used) + " bytes more than the segments of program.txt have");
    return true;
}

}  // namespace nue::legacy::arm
