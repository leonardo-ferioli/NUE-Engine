#include "nue_legacy/sh/program.hpp"
#include "nue_legacy/machine/endian.hpp"

#include <cstdio>
#include <memory>

namespace nue::legacy::sh {

// The file: "NSHP", version, then every field in the order of the structures; strings and byte arrays are their length and their bytes. Little-endian.
static constexpr uint32_t kMagic = 0x5048534Eu, kVersion = 1;

const ProgramSection* Program::section_at(uint32_t address) const {
    for (const ProgramSection& s : sections) if (address - s.address < s.bytes.size()) return &s;
    return nullptr;
}

bool Program::read_half(uint32_t section, uint32_t address, uint16_t* out) const {
    const ProgramSection& s = sections[section];
    const uint64_t at = address - s.address;
    if ((address & 1) || at + 2 > s.bytes.size()) return false;
    *out = big_endian(profile) ? machine::load_be<uint16_t>(s.bytes.data() + at) : machine::load_le<uint16_t>(s.bytes.data() + at);
    return true;
}
bool Program::read_word(uint32_t section, uint32_t address, uint32_t* out) const {
    const ProgramSection& s = sections[section];
    const uint64_t at = address - s.address;
    if ((address & 1) || at + 4 > s.bytes.size()) return false;
    *out = big_endian(profile) ? machine::load_be<uint32_t>(s.bytes.data() + at) : machine::load_le<uint32_t>(s.bytes.data() + at);
    return true;
}

namespace {
class Out {
public:
    std::vector<uint8_t> data;
    void u32(uint32_t v) { for (int i = 0; i < 4; ++i) data.push_back(uint8_t(v >> (8 * i))); }
    void text(const std::string& s) { u32(uint32_t(s.size())); data.insert(data.end(), s.begin(), s.end()); }
    void blob(const std::vector<uint8_t>& b) { u32(uint32_t(b.size())); data.insert(data.end(), b.begin(), b.end()); }
};
class In {
public:
    In(const uint8_t* p, size_t n) : p_(p), left_(n) {}
    bool ok = true;
    uint32_t u32() {
        if (left_ < 4) { ok = false; left_ = 0; return 0; }
        const uint32_t v = machine::load_le<uint32_t>(p_);
        p_ += 4;
        left_ -= 4;
        return v;
    }
    std::string text() { const uint32_t n = length(1); std::string s(reinterpret_cast<const char*>(p_), n); step(n); return s; }
    std::vector<uint8_t> blob() { const uint32_t n = length(1); std::vector<uint8_t> b(p_, p_ + n); step(n); return b; }
    uint32_t length(size_t least) {                    // a count of things that take at least `least` bytes each
        const uint32_t n = u32();
        if (n > left_ / least) { ok = false; return 0; }
        return n;
    }
private:
    void step(size_t n) { p_ += n; left_ -= n; }
    const uint8_t* p_;
    size_t left_;
};
}  // namespace

std::vector<uint8_t> Program::save() const {
    Out o;
    o.u32(kMagic); o.u32(kVersion); o.u32(uint32_t(profile)); o.text(name); o.u32(entry);
    o.u32(uint32_t(sections.size()));
    for (const ProgramSection& s : sections) {
        o.text(s.name); o.u32(s.address); o.blob(s.bytes); o.u32(uint32_t(s.code) | uint32_t(s.resident) << 1);
        o.u32(uint32_t(s.ignored.size()));
        for (const ProgramRange& r : s.ignored) { o.u32(r.address); o.u32(r.size); }
    }
    o.u32(uint32_t(functions.size()));
    for (const ProgramFunction& f : functions) { o.text(f.name); o.u32(f.section); o.u32(f.address); o.u32(f.size); }
    return std::move(o.data);
}

bool Program::load(const uint8_t* data, size_t bytes, Program* out, std::string* error) {
    auto fail = [&](const char* text) { if (error) *error = text; return false; };
    In in(data, bytes);
    if (in.u32() != kMagic) return fail("not a program description (.nshp)");
    if (in.u32() != kVersion) return fail("a program description of another version");
    Program p;
    const uint32_t profile = in.u32();
    if (profile == 0 || profile >= uint32_t(Profile::count)) return fail("unknown processor in the program description");
    p.profile = Profile(profile);
    p.name = in.text();
    p.entry = in.u32();
    p.sections.resize(in.length(20));
    for (ProgramSection& s : p.sections) {
        s.name = in.text(); s.address = in.u32(); s.bytes = in.blob();
        const uint32_t flags = in.u32();
        s.code = flags & 1; s.resident = flags & 2;
        s.ignored.resize(in.length(8));
        for (ProgramRange& r : s.ignored) { r.address = in.u32(); r.size = in.u32(); }
    }
    p.functions.resize(in.length(16));
    for (ProgramFunction& f : p.functions) { f.name = in.text(); f.section = in.u32(); f.address = in.u32(); f.size = in.u32(); }
    if (!in.ok) return fail("the program description is cut short");
    for (const ProgramFunction& f : p.functions) if (f.section >= p.sections.size()) return fail("a function of a section that does not exist");
    *out = std::move(p);
    return true;
}

namespace { struct Close { void operator()(std::FILE* f) const { std::fclose(f); } }; }

bool Program::save_file(const std::string& path) const {
    const std::vector<uint8_t> data = save();
    std::unique_ptr<std::FILE, Close> f(std::fopen(path.c_str(), "wb"));
    return f && std::fwrite(data.data(), 1, data.size(), f.get()) == data.size();
}

bool Program::load_file(const std::string& path, Program* out, std::string* error) {
    std::unique_ptr<std::FILE, Close> f(std::fopen(path.c_str(), "rb"));
    if (!f) { if (error) *error = "cannot open " + path; return false; }
    std::vector<uint8_t> data;
    uint8_t part[65536];
    while (const size_t n = std::fread(part, 1, sizeof part, f.get())) data.insert(data.end(), part, part + n);
    return load(data.data(), data.size(), out, error);
}

}  // namespace nue::legacy::sh
