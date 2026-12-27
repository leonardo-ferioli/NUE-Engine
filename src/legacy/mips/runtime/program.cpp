#include "nue_legacy/mips/program.hpp"
#include "nue_legacy/mips/endian.hpp"

#include <cstdio>
#include <memory>

namespace nue::legacy::mips {

// The file: "NMIP", version, then every field in the order of the structures; strings and byte arrays are their length and their bytes. Little-endian.
static constexpr uint32_t kMagic = 0x50494D4Eu, kVersion = 1;

const ProgramSection* Program::section_at(uint32_t address) const {
    for (const ProgramSection& s : sections) if (address - s.address < s.size) return &s;
    return nullptr;
}

bool Program::read_word(uint32_t address, uint32_t* out) const {
    const ProgramSection* s = section_at(address);
    if (!s || (address & 3) || address - s->address + 4 > s->size) return false;
    const uint32_t at = address - s->address;
    unsigned char raw[4] = {};
    for (uint32_t i = 0; i < 4; ++i) if (at + i < s->bytes.size()) raw[i] = s->bytes[at + i];
    *out = big_endian(profile) ? load_guest<uint32_t, true>(raw) : load_guest<uint32_t, false>(raw);
    return true;
}

namespace {
class Out {
public:
    std::vector<uint8_t> data;
    void u32(uint32_t v) { for (int i = 0; i < 4; ++i) data.push_back(uint8_t(v >> (8 * i))); }
    void u64(uint64_t v) { u32(uint32_t(v)); u32(uint32_t(v >> 32)); }
    void text(const std::string& s) { u32(uint32_t(s.size())); data.insert(data.end(), s.begin(), s.end()); }
    void blob(const std::vector<uint8_t>& b) { u32(uint32_t(b.size())); data.insert(data.end(), b.begin(), b.end()); }
};
class In {
public:
    In(const uint8_t* p, size_t n) : p_(p), left_(n) {}
    bool ok = true;
    uint32_t u32() {
        if (left_ < 4) { ok = false; return 0; }
        const uint32_t v = load_guest<uint32_t, false>(p_);
        p_ += 4;
        left_ -= 4;
        return v;
    }
    uint64_t u64() { const uint64_t low = u32(); return low | uint64_t(u32()) << 32; }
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
    o.u32(kMagic); o.u32(kVersion); o.u32(uint32_t(profile)); o.text(name); o.u32(entry); o.u32(gp);
    o.u32(uint32_t(sections.size()));
    for (const ProgramSection& s : sections) {
        o.text(s.name); o.u32(s.address); o.u32(s.size); o.blob(s.bytes);
        o.u32(uint32_t(s.code) | uint32_t(s.writable) << 1 | uint32_t(s.relocatable) << 2); o.u64(s.key);
    }
    o.u32(uint32_t(symbols.size()));
    for (const ProgramSymbol& s : symbols) { o.text(s.name); o.u32(s.section); o.u32(s.offset); o.u32(s.size); o.u32(uint32_t(s.kind)); }
    o.u32(uint32_t(relocations.size()));
    for (const ProgramRelocation& r : relocations) { o.u32(r.section); o.u32(r.offset); o.u32(uint32_t(r.type)); o.u32(r.target_section); o.u32(r.target_offset); }
    o.u32(uint32_t(imports.size()));
    for (const ProgramImport& i : imports) { o.text(i.library); o.text(i.name); o.u32(i.id); o.u32(i.address); }
    return std::move(o.data);
}

bool Program::load(const uint8_t* data, size_t bytes, Program* out, std::string* error) {
    auto fail = [&](const char* text) { if (error) *error = text; return false; };
    In in(data, bytes);
    if (in.u32() != kMagic) return fail("not a program description (.nmp)");
    if (in.u32() != kVersion) return fail("a program description of another version");
    Program p;
    const uint32_t profile = in.u32();
    if (profile >= uint32_t(Profile::count)) return fail("unknown processor in the program description");
    p.profile = Profile(profile);
    p.name = in.text();
    p.entry = in.u32();
    p.gp = in.u32();
    p.sections.resize(in.length(32));
    for (ProgramSection& s : p.sections) {
        s.name = in.text(); s.address = in.u32(); s.size = in.u32(); s.bytes = in.blob();
        const uint32_t flags = in.u32();
        s.code = flags & 1; s.writable = flags & 2; s.relocatable = flags & 4;
        s.key = in.u64();
        if (s.bytes.size() > s.size) return fail("a section with more bytes than its size");
    }
    p.symbols.resize(in.length(20));
    for (ProgramSymbol& s : p.symbols) { s.name = in.text(); s.section = in.u32(); s.offset = in.u32(); s.size = in.u32(); s.kind = SymbolKind(in.u32() % 3); }
    p.relocations.resize(in.length(20));
    for (ProgramRelocation& r : p.relocations) { r.section = in.u32(); r.offset = in.u32(); r.type = RelocationType(in.u32()); r.target_section = in.u32(); r.target_offset = in.u32(); }
    p.imports.resize(in.length(16));
    for (ProgramImport& i : p.imports) { i.library = in.text(); i.name = in.text(); i.id = in.u32(); i.address = in.u32(); }
    if (!in.ok) return fail("the program description is cut short");
    for (const ProgramSymbol& s : p.symbols) if (s.section >= p.sections.size()) return fail("a symbol of a section that does not exist");
    for (const ProgramRelocation& r : p.relocations) if (r.section >= p.sections.size() || r.target_section >= p.sections.size()) return fail("a relocation of a section that does not exist");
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

}  // namespace nue::legacy::mips
