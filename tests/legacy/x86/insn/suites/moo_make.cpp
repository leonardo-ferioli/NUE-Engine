// Recompiles instructions that were recorded from an Intel 386EX (SingleStepTests/80386, public domain), from its files *.MOO:
//
//   moo_make <folder> <files> <the files> <tests of each file>
//
// They were recorded in real mode, and a program of the console runs in protected mode with 32 bits. The same instruction there has the opposite prefixes: 66 and 67 go
// where they are, and come where they are not. A segment began at 16 times its register; since recompiled code gets the address of the guest's address 0 as an argument,
// that is where the segment goes, so a test that uses one segment can be run. Left out: tests that use two (movs from ds to es, push of memory), jumps, exceptions,
// selectors, and what the oracle leaves out as well.
#include "../forms.hpp"
#include "moo.hpp"

#include "recomp/unit.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>

namespace x86 = nue::legacy::x86;
namespace tool = nue::legacy::x86::tool;
using namespace insn;

namespace {

[[noreturn]] void fail(const std::string& why) { std::fprintf(stderr, "moo_make: %s\n", why.c_str()); std::exit(1); }

// The format is described in doc/moo_format_v1.md of dbalsom/moo: chunks of a name, a length and their contents, which may be chunks again.
struct Chunk { const uint8_t* at; const uint8_t* end; };
uint32_t word(const uint8_t* p) { uint32_t v; std::memcpy(&v, p, 4); return v; }
template <class F> void chunks(Chunk c, F&& f) {
    while (c.end - c.at >= 8) {
        const uint32_t size = word(c.at + 4);
        if (size > uint32_t(c.end - c.at) - 8) return;
        f(std::string(reinterpret_cast<const char*>(c.at), 4), Chunk{c.at + 8, c.at + 8 + size});
        c.at += 8 + size;
    }
}

enum Register { CR0, CR3, EAX, EBX, ECX, EDX, ESI, EDI, EBP, ESP, CS, DS, ES, FS, GS, SS, EIP, EFLAGS, DR6, DR7, kRegisters };
constexpr Register kOrder[8] = {EAX, ECX, EDX, EBX, ESP, EBP, ESI, EDI};       // the processor's numbering
void read_registers(Chunk c, uint32_t* to) {
    if (c.end - c.at < 4) return;
    const uint32_t there = word(c.at);
    c.at += 4;
    for (int n = 0; n < kRegisters && c.end - c.at >= 4; ++n) if (there >> n & 1) { to[n] = word(c.at); c.at += 4; }
}
void read_memory(Chunk c, std::vector<uint32_t>& to) {                  // address | value << 24: the machine had 16 MiB
    if (c.end - c.at < 4) return;
    uint32_t count = word(c.at);
    for (c.at += 4; count && c.end - c.at >= 5; --count, c.at += 5) to.push_back((word(c.at) & 0xFFFFFF) | uint32_t(c.at[4]) << 24);
}

struct Recorded {
    uint32_t index = 0;
    Bytes bytes;
    uint32_t in[kRegisters] = {}, out[kRegisters] = {}, masks[kRegisters];
    std::vector<uint32_t> before, after;
    bool exception = false;
};
Recorded read_test(Chunk c, const uint32_t* masks) {
    Recorded t;
    std::copy(masks, masks + kRegisters, t.masks);
    t.index = word(c.at);
    c.at += 4;
    chunks(c, [&](const std::string& name, Chunk part) {
        if (name == "BYTS") { const uint32_t n = std::min(word(part.at), uint32_t(part.end - part.at) - 4); t.bytes.assign(part.at + 4, part.at + 4 + n); }
        if (name == "EXCP") t.exception = true;
        if (name == "INIT") chunks(part, [&](const std::string& what, Chunk p) { if (what == "RG32") read_registers(p, t.in); if (what == "RAM ") read_memory(p, t.before); });
        if (name == "FINA") {
            std::copy(t.in, t.in + kRegisters, t.out);                  // only what changed is there
            chunks(part, [&](const std::string& what, Chunk p) { if (what == "RG32") read_registers(p, t.out); if (what == "RM32") read_registers(p, t.masks); if (what == "RAM ") read_memory(p, t.after); });
        }
    });
    return t;
}

Bytes for_32_bits(const Bytes& b) {
    bool operand = false, address = false;
    Bytes prefixes;
    size_t at = 0;
    for (; at < b.size(); ++at) {
        const uint8_t v = b[at];
        if (v == 0x66) operand = true;
        else if (v == 0x67) address = true;
        else if (v == 0x26 || v == 0x2E || v == 0x36 || v == 0x3E || v == 0x64 || v == 0x65 || v == 0xF0 || v == 0xF2 || v == 0xF3) prefixes.push_back(v);
        else break;
    }
    if (!operand) prefixes.push_back(0x66);
    if (!address) prefixes.push_back(0x67);
    return prefixes + Bytes(b.begin() + ptrdiff_t(at), b.end());
}

// The segment that every access of the instruction goes through: its register, or -1 for none and -2 for several.
int segment_of(const Insn& i) {
    int only = -1;
    for (unsigned n = 0; n < i.d.operand_count; ++n) {
        const ZydisDecodedOperand& o = i.op[n];
        if (!is_memory(o) || o.mem.type == ZYDIS_MEMOP_TYPE_AGEN) continue;
        static constexpr int kSegments[] = {ES, CS, SS, DS, FS, GS};
        const int s = o.mem.segment >= ZYDIS_REGISTER_ES && o.mem.segment <= ZYDIS_REGISTER_GS ? kSegments[o.mem.segment - ZYDIS_REGISTER_ES] : DS;
        if (only != -1 && only != s) return -2;
        only = s;
    }
    return only;
}

struct Made { moo::Test test; std::vector<uint32_t> before, after; Bytes code; };
std::map<std::string, int> left_out;

bool make(const Recorded& t, const std::string& file, Made& made) {
    const auto no = [&](const char* why) { ++left_out[why]; return false; };
    if (t.exception) return no("an exception");
    if (t.bytes.size() < 2 || t.bytes.back() != 0xF4) return no("no hlt behind the instruction");
    const Bytes code = for_32_bits(Bytes(t.bytes.begin(), t.bytes.end() - 1));
    const Insn i = decode(code);
    if (!i.valid) return no("not one instruction in 32-bit mode");
    // Without an index the scale means nothing, to every processor but this one: it scaled the base.
    if (i.d.raw.sib.offset && i.d.raw.sib.index == 4 && code[i.d.raw.sib.offset] >> 6) return no("a scale and no index");
    const Suite suite = suite_of(i);
    if (suite != Suite::Integer && suite != Suite::String) return no("jumps, selectors, ports, what belongs to ring 0");
    Case how;
    describe(i, how);                                                   // for the flags; where it says no, it is about addresses, and these are given
    const int segment = segment_of(i);
    if (segment == -2) return no("two segments");
    // The stack of a 16-bit segment goes round at 64 KiB, and only sp and bp count: what the upper half of esp holds afterwards is a matter of the 386.
    const bool stack = i.d.meta.category == ZYDIS_CATEGORY_PUSH || i.d.meta.category == ZYDIS_CATEGORY_POP || i.mnemonic() == ZYDIS_MNEMONIC_ENTER || i.mnemonic() == ZYDIS_MNEMONIC_LEAVE;
    const bool frame = i.mnemonic() == ZYDIS_MNEMONIC_ENTER || i.mnemonic() == ZYDIS_MNEMONIC_LEAVE;
    if (stack && (t.in[ESP] < 0x100 || t.in[ESP] > 0xFF00 || (frame && (t.in[EBP] < 0x100 || t.in[EBP] > 0xFF00)))) return no("a stack that goes round at 64 KiB");

    moo::Test& to = made.test;
    to = {};
    to.segment = segment < 0 || segment == FS || segment == GS ? 0 : (t.in[segment] & 0xFFFF) << 4;
    to.fs = (t.in[FS] & 0xFFFF) << 4;
    to.gs = (t.in[GS] & 0xFFFF) << 4;
    for (int n = 0; n < 8; ++n) { to.in[n] = t.in[kOrder[n]]; to.out[n] = t.out[kOrder[n]]; to.masks[n] = t.masks[kOrder[n]]; }
    if (stack) to.masks[4] &= 0xFFFF;
    to.flags_in = t.in[EFLAGS] & 0xFFFF;                                // the upper half is that of a register the 386 does not have: ones
    to.flags_out = t.out[EFLAGS] & 0xFFFF;
    uint32_t open = 0;                                                  // as compare.cpp has it, for the count that this test has
    const uint32_t count = (how.count == kInCl ? to.in[1] & 0xFF : how.count) & 31;
    if (how.shift != Shift::None && count) {
        if (count != 1) open |= 0x800;
        if (how.shift != Shift::Around) open |= 0x10;
        if (how.shift == Shift::Out && count >= how.bits) open |= 1;
        if (how.shift == Shift::Double && count > how.bits) return no("a double shift by more bits than the operand has");
    }
    to.flags_mask = t.masks[EFLAGS] & ((how.flags & ~open) | 0x7600);   // and DF IF IOPL NT
    std::snprintf(to.file, sizeof(to.file), "%s", file.c_str());
    to.index = t.index;
    std::snprintf(to.text, sizeof(to.text), "%s", text_of(code).c_str());
    made.before = t.before;
    made.after = t.after;
    to.before = uint32_t(t.before.size());
    to.after = uint32_t(t.after.size());
    made.code = code;
    return true;
}

void write_text(const std::filesystem::path& path, const std::string& text) {
    std::ofstream out(path, std::ios::binary);
    out << text;
    out.close();
    if (!out) fail("cannot write " + path.string());
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 5) fail("<folder> <files> <the files> <tests of each file>");
    const std::filesystem::path folder = argv[1], source = argv[3];
    const uint32_t files = uint32_t(std::atoi(argv[2])), most = uint32_t(std::atoi(argv[4]));
    std::vector<std::filesystem::path> paths;
    for (const auto& e : std::filesystem::directory_iterator(source)) if (e.path().extension() == ".MOO") paths.push_back(e.path());
    std::sort(paths.begin(), paths.end());
    std::vector<Made> all;
    size_t used = 0;
    for (const auto& path : paths) {
        std::ifstream in(path, std::ios::binary);
        const std::vector<uint8_t> data{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
        uint32_t masks[kRegisters];
        std::fill(std::begin(masks), std::end(masks), 0xFFFFFFFFu);
        std::vector<Chunk> tests;
        chunks({data.data(), data.data() + data.size()}, [&](const std::string& name, Chunk c) {
            if (name == "RM32") read_registers(c, masks);
            if (name == "TEST" && c.end - c.at > 4) tests.push_back(c);
        });
        // Spread over the file, so that its edge cases are among them.
        uint32_t taken = 0;
        const size_t step = std::max<size_t>(1, tests.size() / (3 * most + 1));
        for (size_t n = 0; n < tests.size() && taken < most; n += step) {
            Made m;
            if (!make(read_test(tests[n], masks), path.stem().string(), m)) continue;
            all.push_back(std::move(m));
            ++taken;
        }
        used += taken != 0;
    }
    const auto tell = [&] {
        std::printf("moo: %zu tests from %zu of %zu files\n", all.size(), used, paths.size());
        for (const auto& [why, count] : left_out) std::printf("  left out: %d with %s\n", count, why.c_str());
    };
    if (all.empty()) { tell(); fail("no tests in " + source.string()); }

    tool::Unit unit;
    Bytes code;
    for (Made& m : all) {
        while (code.size() % 16) code.push_back(0xCC);
        m.test.address = kCode + uint32_t(code.size());
        code.insert(code.end(), m.code.begin(), m.code.end());
        code.push_back(0x90);
        code.push_back(0xC3);
        unit.options.functions[m.test.address] = uint32_t(m.code.size()) + 2;
    }
    unit.program.name = "moo";
    unit.program.entry = kCode;
    unit.program.sections.push_back({".text", kCode, uint32_t(code.size()), true, false, code});
    unit.options.out = folder;
    unit.options.files = files;
    unit.options.pointers = unit.options.gaps = false;
    unit.options.comments = true;
    unit.decoder = std::make_unique<tool::Decoder>(unit.program);
    std::string error;
    tool::find_functions(unit);
    if (!tool::write_files(unit, &error)) fail(error);
    for (const std::string& p : unit.problems) std::fprintf(stderr, "%s\n", p.c_str());
    if (!unit.problems.empty()) fail("not everything is translated");
    write_text(folder / "moo.tests.cpp", "#include \"moo.module.cpp\"\n");

    std::ofstream out(folder / "moo.tests", std::ios::binary);
    const moo::Head head = {uint32_t(all.size()), 0};
    out.write(reinterpret_cast<const char*>(&head), sizeof(head));
    for (const Made& m : all) {
        out.write(reinterpret_cast<const char*>(&m.test), sizeof(m.test));
        out.write(reinterpret_cast<const char*>(m.before.data()), std::streamsize(4 * m.before.size()));
        out.write(reinterpret_cast<const char*>(m.after.data()), std::streamsize(4 * m.after.size()));
    }
    out.close();
    if (!out) fail("cannot write the tests");
    tell();
    return 0;
}
