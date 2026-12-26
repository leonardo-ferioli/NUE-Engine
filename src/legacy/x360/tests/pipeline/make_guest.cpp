// Writes guest.elf (big-endian ELF32, PowerPC) and its config: six functions assembled by hand. bad.elf has an instruction word that does not exist.
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <string>
#include <vector>

namespace {
using u32 = uint32_t;
constexpr u32 kBase = 0x82000000u, kText = 0x1000u;   // file offset == offset from the image base

u32 d(u32 op, u32 rt, u32 ra, int imm) { return op << 26 | rt << 21 | ra << 16 | (u32(imm) & 0xFFFF); }
u32 x(u32 rt, u32 ra, u32 rb, u32 xo) { return 31u << 26 | rt << 21 | ra << 16 | rb << 11 | xo << 1; }
u32 std_(u32 rs, int off, u32 ra) { return d(62, rs, ra, off); }
u32 ld(u32 rt, int off, u32 ra) { return d(58, rt, ra, off); }
u32 mr(u32 ra, u32 rs) { return x(rs, ra, rs, 444); }
constexpr u32 kBlr = 0x4E800020, kBctrl = 0x4E800421, kMflr12 = 0x7D8802A6, kMtlr12 = 0x7D8803A6;

std::vector<u32> add() { return { x(3, 3, 4, 266), kBlr }; }   // u32 add(a, b)

// u32 fold(const u32* values, u32 count, u32 (*fn)(u32, u32)): result = fn(result, value) over the array, stored after its last element as well
std::vector<u32> fold() {
    return { kMflr12, d(36, 12, 1, -8), std_(31, -16, 1), std_(30, -24, 1), std_(29, -32, 1), d(37, 1, 1, -112),
             mr(31, 3), mr(30, 4), mr(29, 5), d(14, 3, 0, 0),
             d(32, 4, 31, 0), 31u << 26 | 29u << 21 | 9u << 16 | 467u << 1 /* mtctr r29 */, kBctrl, d(14, 31, 31, 4), d(13, 30, 30, -1),
             16u << 26 | 4u << 21 | 2u << 16 | (u32(-20) & 0xFFFC) /* bne -5 instructions */,
             d(36, 3, 31, 0), d(14, 1, 1, 112), d(32, 12, 1, -8), kMtlr12, ld(31, -16, 1), ld(30, -24, 1), ld(29, -32, 1), kBlr };
}

// void vadd(const float4* a, const float4* b, float4* out)
std::vector<u32> vadd() {
    return { x(0, 0, 3, 103), x(1, 0, 4, 103), 4u << 26 | 0u << 21 | 0u << 16 | 1u << 11 | 10u /* vaddfp v0,v0,v1 */, x(0, 0, 5, 231), kBlr };
}

// u32 chain(u32 a, u32 b): add(add(a, b), b) with direct calls; b lives in r31 across the first one. `at` is its distance from add, in bytes.
std::vector<u32> chain(int at) {
    auto bl = [at](int index) { return 18u << 26 | (u32(-(at + index * 4)) & 0x03FFFFFC) | 1u; };
    return { kMflr12, d(36, 12, 1, -8), std_(31, -16, 1), d(37, 1, 1, -112), mr(31, 4), bl(5), mr(4, 31), bl(7),
             d(14, 1, 1, 112), d(32, 12, 1, -8), kMtlr12, ld(31, -16, 1), kBlr };
}

// void copy16(const void* from, void* to, u32* word): 16 bytes between any two addresses, and one word of them with stvewx
std::vector<u32> copy16() {
    return { d(14, 9, 0, 16), x(0, 0, 3, 519) /* lvlx v0,0,r3 */, x(1, 9, 3, 551) /* lvrx v1,r9,r3 */, 4u << 26 | 0u << 21 | 0u << 16 | 1u << 11 | 1156u /* vor v0,v0,v1 */,
             x(0, 0, 4, 647) /* stvlx v0,0,r4 */, x(0, 9, 4, 679) /* stvrx v0,r9,r4 */, x(0, 0, 5, 199) /* stvewx v0,0,r5 */, kBlr };
}

// void shifts(const u32x4* a, const u32x4* n, u32x4* out): out[0] = a << n, out[1] = a >> n, out[2] = a >> n with its sign
std::vector<u32> shifts() {
    auto v = [](u32 vt, u32 xo) { return 4u << 26 | vt << 21 | 0u << 16 | 1u << 11 | xo; };
    return { x(0, 0, 3, 103), x(1, 0, 4, 103), v(2, 388), v(3, 644), v(4, 900), x(2, 0, 5, 231), d(14, 9, 0, 16), x(3, 9, 5, 231), d(14, 9, 0, 32), x(4, 9, 5, 231), kBlr };
}

struct Blob {
    std::vector<uint8_t> bytes;
    void at(size_t o, u32 v, int n = 4) {
        if (bytes.size() < o + size_t(n)) bytes.resize(o + size_t(n));
        for (int i = 0; i < n; ++i) bytes[o + size_t(i)] = uint8_t(v >> (8 * (n - 1 - i)));
    }
};

bool write(const std::string& path, const std::vector<std::vector<u32>>& functions) {
    Blob f;
    size_t text = kText;
    std::vector<std::pair<u32, u32>> table;   // address, instructions
    for (const auto& fn : functions) {
        table.push_back({ kBase + u32(text), u32(fn.size()) });
        for (u32 w : fn) { f.at(text, w); text += 4; }
    }
    const size_t pdata = (text + 63) & ~size_t(63);
    for (size_t i = 0; i < table.size(); ++i) {
        f.at(pdata + i * 8, table[i].first);
        f.at(pdata + i * 8 + 4, 1u << 30 | table[i].second << 8);   // 32-bit code, length, no prologue
    }
    const std::string names = std::string("\0.text\0.pdata\0.shstrtab\0", 24);
    const size_t strings = pdata + table.size() * 8, headers = (strings + names.size() + 63) & ~size_t(63);
    for (size_t i = 0; i < names.size(); ++i) f.at(strings + i, uint8_t(names[i]), 1);

    const uint8_t ident[] = { 0x7F, 'E', 'L', 'F', 1, 2, 1 };
    for (size_t i = 0; i < sizeof ident; ++i) f.bytes[i] = ident[i];
    f.at(16, 2, 2); f.at(18, 20, 2); f.at(20, 1);                        // executable, PowerPC
    f.at(24, table[0].first); f.at(28, 52); f.at(32, u32(headers));      // entry, program headers, section headers
    f.at(40, 52, 2); f.at(42, 32, 2); f.at(44, 1, 2); f.at(46, 40, 2); f.at(48, 4, 2); f.at(50, 3, 2);
    const u32 segment[] = { 1, 0, kBase, kBase, u32(headers + 160), u32(headers + 160), 5, 0x1000 };
    for (size_t i = 0; i < 8; ++i) f.at(52 + i * 4, segment[i]);
    const u32 sections[4][10] = { {},
        { 1, 1, 6, kBase + kText, kText, u32(text - kText), 0, 0, 4, 0 },
        { 7, 1, 2, kBase + u32(pdata), u32(pdata), u32(table.size() * 8), 0, 0, 4, 0 },
        { 14, 3, 0, kBase + u32(strings), u32(strings), u32(names.size()), 0, 0, 1, 0 } };
    for (size_t s = 0; s < 4; ++s)
        for (size_t i = 0; i < 10; ++i) f.at(headers + s * 40 + i * 4, sections[s][i]);
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char*>(f.bytes.data()), std::streamsize(f.bytes.size()));
    return out.good();
}

bool config(const std::string& dir, const char* name, const char* out, const char* options = "", const char* elf = nullptr) {
    std::ofstream f(dir + "/" + name + ".toml");
    f << "[main]\nfile_path = \"" << (elf ? elf : name) << ".elf\"\nout_directory_path = \"" << out << "\"\n" << options;
    return f.good();
}
}  // namespace

// Everything that keeps registers out of ctx, as a port sets it for speed.
constexpr const char* kFast = "ctr_as_local = true\nxer_as_local = true\nreserved_as_local = true\ncr_as_local = true\nskip_msr = true\n"
    "non_volatile_as_local = true\nchunk_by_address = 0x20000\ndirect_calls = true\nvolatile_as_local = true\nelide_return_lr = true\nskip_flush_mode = true\n";

int main(int argc, char** argv) {
    if (argc != 2) return std::fprintf(stderr, "usage: nue_x360_make_guest <directory>\n"), 2;
    const std::string dir = argv[1];
    const bool ok = write(dir + "/guest.elf", { add(), fold(), vadd(), chain((2 + 24 + 5) * 4), copy16(), shifts() }) && config(dir, "guest", "ppc") &&
                    config(dir, "fast", "ppc_fast", kFast, "guest") &&
                    write(dir + "/bad.elf", { { 0x04000000u | 0x7FFu, kBlr } }) && config(dir, "bad", "ppc_bad") && config(dir, "missing", "ppc_missing");
    return ok ? 0 : 1;
}
