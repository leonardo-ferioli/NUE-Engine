// Results that a Wii U gave, recorded by decaf-emu (https://github.com/decaf-emu/decaf-emu, tests/cpu/data/wiiu). That repository is under the GPL: nothing of it is
// here, and the test reads the files from a checkout, whose folder is in the environment variable NUE_DECAF_TESTS. Without it the case `recorded` is skipped (77).
//
// A file is a count of 64 bits and as many records, all little-endian: the instruction, the state before it and the state after it. A state is XER, CR, FPSCR, CTR,
// r3 to r6 and f1 to f4. The case `reader` tries that on files the test writes itself.
#include "guest.h"
#include "asm/assemble.hpp"
#include "conformance/decaf/instructions.hpp"
#include "nue_legacy/ppc/guest.hpp"
#include "nue_test.h"

#include <cstdlib>
#include <fstream>
#include <map>

using namespace nue::legacy::ppc;
using namespace nue::legacy::ppc::test;

namespace {
struct Recorded { uint32_t xer, cr, fpscr, ctr, r[4]; uint64_t f[4]; };
struct Record { uint32_t word; Recorded before, after; };
constexpr size_t kStateBytes = 64, kRecordBytes = 4 + 2 * kStateBytes;

uint64_t little(const uint8_t* p, int bytes) {
    uint64_t v = 0;
    for (int k = bytes - 1; k >= 0; --k) v = v << 8 | p[k];
    return v;
}
Recorded state(const uint8_t* p) {
    Recorded s;
    uint32_t* const words[] = {&s.xer, &s.cr, &s.fpscr, &s.ctr, &s.r[0], &s.r[1], &s.r[2], &s.r[3]};
    for (int n = 0; n < 8; ++n) *words[n] = uint32_t(little(p + 4 * n, 4));
    for (int n = 0; n < 4; ++n) s.f[n] = little(p + 32 + 8 * n, 8);
    return s;
}
bool read(const std::filesystem::path& path, std::vector<Record>& records) {
    std::ifstream file(path, std::ios::binary);
    const std::vector<char> raw((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    const uint8_t* p = reinterpret_cast<const uint8_t*>(raw.data());
    if (raw.size() < 8 || (raw.size() - 8) % kRecordBytes || little(p, 8) != (raw.size() - 8) / kRecordBytes) return false;
    records.clear();
    for (size_t at = 8; at < raw.size(); at += kRecordBytes) records.push_back({uint32_t(little(p + at, 4)), state(p + at + 4), state(p + at + 4 + kStateBytes)});
    return true;
}

struct Console {
    PPCFunctionTable table{ppc_miss(static_cast<const PPCContext*>(nullptr))};
    PPCContext ctx;
    std::map<uint32_t, uint32_t> functions;                             // by the word of the instruction
    int shown = 0;

    Console() {
        ppc_add_module(table, guest_module);
        ppc_clear(ctx, table);
        uint32_t address = 0x02000000;
        for (const std::string& line : recorded_instructions()) {
            uint32_t word = 0;
            CHECK(tool::assemble(line, address, word));
            functions.emplace(word, address);
            address += 8;
        }
    }
    // Whether the recompiled instruction does what the console did. The status bits of FPSCR are not compared: no operation sets them here.
    bool agrees(const Record& r, bool tell) {
        static uint8_t no_memory[16];
        PPCCRRegister* const cr[8] = {&ctx.cr0, &ctx.cr1, &ctx.cr2, &ctx.cr3, &ctx.cr4, &ctx.cr5, &ctx.cr6, &ctx.cr7};
        for (int n = 0; n < 4; ++n) { ctx.r[3 + n].u64 = r.before.r[n]; ctx.f[1 + n].u64 = r.before.f[n]; ctx.f[1 + n].ps1_u64 = 0; }
        for (int n = 0; n < 8; ++n) cr[n]->set(r.before.cr >> (28 - 4 * n));
        ctx.xer.set(r.before.xer);
        ctx.ctr.u64 = r.before.ctr;
        ppc_write_fpscr(ctx, r.before.fpscr, ~0u);
        ppc_call(ctx, no_memory, functions.at(r.word));
        Recorded found = {ctx.xer.get(), 0, ppc_read_fpscr(ctx), ctx.ctr.u32, {ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32}, {ctx.f1.u64, ctx.f2.u64, ctx.f3.u64, ctx.f4.u64}};
        for (int n = 0; n < 8; ++n) found.cr |= cr[n]->get() << (28 - 4 * n);
        ppc_write_fpscr(ctx, 0, ~0u);
        bool same = found.xer == r.after.xer && found.cr == r.after.cr && found.ctr == r.after.ctr && (found.fpscr & 7) == (r.after.fpscr & 7);
        for (int n = 0; n < 4; ++n) same = same && found.r[n] == r.after.r[n] && found.f[n] == r.after.f[n];
        if (same || !tell || ++shown > 40) return same;
        const tool::Insn i = tool::decode(r.word, functions.at(r.word), tool::profile(Cpu::Espresso));
        std::printf("  FAIL %s (fpscr %08x): xer %08x, on the console %08x; cr %08x, %08x\n", text(i).c_str(), r.before.fpscr, found.xer, r.after.xer, found.cr, r.after.cr);
        for (int n = 0; n < 4; ++n) {
            std::printf("       r%d from %08x: %08x, on the console %08x", 3 + n, r.before.r[n], found.r[n], r.after.r[n]);
            std::printf("    f%d from %016llx: %016llx, on the console %016llx\n", 1 + n, (unsigned long long)r.before.f[n], (unsigned long long)found.f[n], (unsigned long long)r.after.f[n]);
        }
        return false;
    }
};

void append(std::vector<uint8_t>& to, uint64_t v, int bytes) { for (int k = 0; k < bytes; ++k) to.push_back(uint8_t(v >> (8 * k))); }
void append(std::vector<uint8_t>& to, const Recorded& s) {
    for (const uint32_t v : {s.xer, s.cr, s.fpscr, s.ctr, s.r[0], s.r[1], s.r[2], s.r[3]}) append(to, v, 4);
    for (const uint64_t v : s.f) append(to, v, 8);
}

// The reader and the comparison, on two files that this case writes: r5 = 7 + -9, f3 = 1.5 + 2.25, and one record with a wrong result.
int reader(const std::filesystem::path& folder) {
    Console console;
    CHECK_EQ(console.functions.size(), size_t(325));
    uint32_t add = 0, fadd = 0;
    CHECK(tool::assemble("add r5, r3, r4", 0, add) && tool::assemble("fadd f3, f1, f2", 0, fadd));
    const Recorded a = {0x20000000, 0x12345678, 0, 9, {7, uint32_t(-9), 1, 2}, {0x3FF8000000000000ull, 0x4002000000000000ull, 5, 6}};
    Recorded sum = a, real = a, wrong = a;
    sum.r[2] = uint32_t(-2);
    real.f[2] = 0x400E000000000000ull;
    real.fpscr = 0x4000;                                                // FPRF says "a positive number": a status bit
    wrong.r[2] = 3;
    std::vector<uint8_t> bytes;
    append(bytes, 3, 8);
    for (const auto& [word, after] : {std::pair{add, sum}, std::pair{fadd, real}, std::pair{add, wrong}}) {
        append(bytes, word, 4);
        append(bytes, a);
        append(bytes, after);
    }
    const std::filesystem::path path = folder / "recorded";
    std::ofstream(path, std::ios::binary).write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
    std::vector<Record> records;
    CHECK(read(path, records));
    CHECK_EQ(records.size(), size_t(3));
    if (records.size() == 3) {
        CHECK(console.agrees(records[0], true));
        CHECK(console.agrees(records[1], true));
        CHECK(!console.agrees(records[2], false));
    }
    std::ofstream(path, std::ios::binary).write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size() - 1));
    CHECK(!read(path, records));                                        // cut short
    return 0;
}

int recorded() {
    const char* where = std::getenv("NUE_DECAF_TESTS");
    if (!where || !*where) {
        std::printf("skipped: NUE_DECAF_TESTS does not name decaf-emu's folder tests/cpu/data/wiiu (or the checkout it is in)\n");
        return 77;
    }
    std::filesystem::path folder = where;
    if (std::filesystem::is_directory(folder / "tests/cpu/data/wiiu")) folder /= "tests/cpu/data/wiiu";
    Console console;
    std::error_code error;
    size_t files = 0, all = 0, unknown = 0;
    for (const auto& entry : std::filesystem::directory_iterator(folder, error)) {
        std::vector<Record> records;
        if (!entry.is_regular_file()) continue;
        if (!read(entry.path(), records)) { std::printf("  %s is not one of these files\n", entry.path().string().c_str()); ++nue_test::failures(); continue; }
        ++files;
        size_t wrong = 0;
        for (const Record& r : records) {
            ++all;
            ++nue_test::checks();
            if (!console.functions.contains(r.word)) { ++unknown; continue; }
            if (!console.agrees(r, true)) { ++wrong; ++nue_test::failures(); }
        }
        if (wrong) std::printf("  %s: %zu of %zu results are not the console's\n", entry.path().filename().string().c_str(), wrong, records.size());
    }
    std::printf("  %zu files, %zu results of the console, %zu of them of instructions that the guest does not have\n", files, all, unknown);
    CHECK(files > 0);
    CHECK_EQ(unknown, size_t(0));
    return 0;
}
}  // namespace

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc != 3) return 2;
    const int code = std::string(argv[2]) == "reader" ? reader(argv[1]) : recorded();
    if (code) return code;
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
