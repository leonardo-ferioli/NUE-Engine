// Writes the guest: one of Andrew Church's routines, assembled by GNU as (CHURCH_OBJECT), as a program with one function. What it reads as data, and what it writes down
// about a failure, is the code itself as the assembler wrote it: original.bin. The program that is recompiled differs from it in two things:
//
//   - words that the recompiler's table does not know are nops. Most of them are the numbers of tables, which nobody runs; the others are encodings with reserved
//     bits set, and the routine finds out that nothing happened. run.cpp counts them as refused;
//   - the file for the Cell has no switch like IGNORE_FPSCR_STATE of the other one, which leaves the status bits of FPSCR out. Its routine check_fpscr gets the
//     instructions that the switch puts there in the other file.
#include "achurch/object.hpp"
#include "achurch/routine.hpp"
#include "asm/assemble.hpp"
#include "nue_legacy/ppc/program.hpp"

#include <cstdio>
#include <map>

using namespace nue::legacy::ppc;
using namespace nue::legacy::ppc::test;

namespace {
std::vector<uint32_t> words_of(std::initializer_list<const char*> lines) {
    std::vector<uint32_t> words;
    for (const char* line : lines) {
        uint32_t w = 0;
        std::string error;
        if (!tool::assemble(line, 0, w, &error)) std::fprintf(stderr, "%s\n", error.c_str());
        words.push_back(w);
    }
    return words;
}
bool leave_status_out(std::vector<uint8_t>& code) {
    const std::vector<uint32_t> compare = words_of({"mfcr r8", "oris r8, r8, 4", "xoris r8, r8, 4", "ori r8, r8, 255", "xori r8, r8, 255", "cmp cr0, 0, r8, r0", "bclr 20, 0"});
    const std::vector<uint32_t> agree = words_of({"mfcr r8", "andi. r8, r8, 255", "or r8, r8, r0", "creqv 2, 2, 2", "ori r0, r0, 0", "ori r0, r0, 0", "bclr 20, 0"});
    int found = 0;
    for (size_t at = 0; at + 4 * compare.size() <= code.size(); at += 4) {
        bool same = true;
        for (size_t k = 0; k < compare.size() && same; ++k) same = word_at(code, at + 4 * k) == compare[k];
        if (!same) continue;
        for (size_t k = 0; k < agree.size(); ++k) set_word(code, at + 4 * k, agree[k]);
        ++found;
    }
    return found == 1;
}

// The places that only a computed LR leads to: some subroutines return behind words that follow their call, a vector or two that they compare with. They begin with
// `mflr rX`, and add the distance to it: `addi rX, rX, 16; mtlr rX`. A loader would know such a place from nothing but the program, too, and says it like the start of a
// function; in a flat function it becomes an entry.
std::vector<uint32_t> returns_behind_data(const std::vector<uint8_t>& code) {
    std::map<uint32_t, uint32_t> skips;                                 // subroutine -> bytes
    for (size_t at = 0; at + 4 <= code.size(); at += 4) {
        const uint32_t x = word_at(code, at) >> 21 & 31;
        if (word_at(code, at) != (0x7C0802A6u | x << 21)) continue;
        for (size_t k = at + 4; k < at + 80 && k + 8 <= code.size(); k += 4) {
            const uint32_t w = word_at(code, k);
            if ((w & 0xFFFF0000u) == (0x38000000u | x << 21 | x << 16) && !(w & 0x8003) && word_at(code, k + 4) == (0x7C0803A6u | x << 21)) { skips[uint32_t(at)] = w & 0xFFFF; break; }
        }
    }
    std::vector<uint32_t> places;
    for (size_t at = 0; at + 4 <= code.size(); at += 4) {
        const tool::Insn i = tool::decode(word_at(code, at), kChurchCode + uint32_t(at), tool::profile(kChurchCpu));
        if (i.op != tool::Op::b || !i.link()) continue;
        if (const auto s = skips.find(i.target() - kChurchCode); s != skips.end()) places.push_back(i.address + 4 + s->second);
    }
    return places;
}
}  // namespace

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    const std::filesystem::path folder = argv[1];
    std::vector<uint8_t> code;
    std::string error;
    if (!ObjectFile(CHURCH_OBJECT).text(code, error)) return std::fprintf(stderr, "%s: %s\n", CHURCH_OBJECT, error.c_str()), 1;
    std::ofstream(folder / "original.bin", std::ios::binary).write(reinterpret_cast<const char*>(code.data()), std::streamsize(code.size()));

    if (kChurchCpu == Cpu::Cell && !leave_status_out(code)) return std::fprintf(stderr, "check_fpscr is not where it was\n"), 1;
    for (size_t at = 0; at < code.size(); at += 4)
        if (tool::decode(word_at(code, at), kChurchCode + uint32_t(at), tool::profile(kChurchCpu)).op == tool::Op::invalid) set_word(code, at, kNop);

    Program p;
    p.name = "guest";
    p.cpu = kChurchCpu;
    p.entry = kChurchCode;
    p.functions.push_back({kChurchCode, kPpcAbsolute, uint32_t(code.size()), "routine"});
    for (const uint32_t place : returns_behind_data(code)) p.functions.push_back({place, kPpcAbsolute, 0, ""});
    p.sections.push_back({".text", kChurchCode, uint32_t(code.size()), true, true, code});
    if (save(p, folder / "program", &error)) return 0;
    std::fprintf(stderr, "%s\n", error.c_str());
    return 1;
}
