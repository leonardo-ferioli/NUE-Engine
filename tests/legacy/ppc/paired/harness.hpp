// What the programs of these tests share: the guest, one thread of it, its registers as the model sees them. The generated header comes first.
#pragma once
#include "guest.h"
#include "nue_legacy/ppc/guest.hpp"
#include "nue_test.h"
#include "paired/list.hpp"
#include "paired/model.hpp"

#include <cstdio>
#include <string>

namespace nue::legacy::ppc::test {

#if defined(NUE_PAIRED_EXACT)
inline constexpr bool kExact = true;
#else
inline constexpr bool kExact = false;
#endif
#if defined(NUE_PAIRED_FAST)
inline constexpr bool kFast = true;                                     // fused_madd = false, exact_estimates = false
#else
inline constexpr bool kFast = false;
#endif
#if defined(__x86_64__) || defined(_M_X64)
inline constexpr bool kFlushesOperands = false;                         // what the host does while FPSCR[NI] makes denormal results 0
#else
inline constexpr bool kFlushesOperands = true;
#endif

struct PairedGuest {
    Program program;
    PPCFunctionTable table{ppc_miss(static_cast<const PPCContext*>(nullptr))};
    PPCContext ctx;
    alignas(64) uint8_t memory[256] = {};                               // at guest address 0
    std::vector<uint32_t> words = paired_words();

    bool open(int argc, char** argv) {
        std::string error;
        if (argc != 2 || !load(std::filesystem::path(argv[1]) / "program", program, &error)) return std::fprintf(stderr, "%s\n", error.c_str()), false;
        ppc_add_module(table, guest_module);
        ppc_clear(ctx, table);
        return guest_module.code_hash == code_hash(program);
    }
    uint32_t at(const char* name) const {
        for (const FunctionSeed& f : program.functions) if (f.name == name) return f.address;
        std::fprintf(stderr, "the guest has no function %s\n", name);
        CHECK(false);
        return 0;
    }
    void call(uint32_t address) { ppc_call(ctx, memory, address); }
    void call(const char* name) { call(at(name)); }
    tool::Insn insn(size_t n) const { return tool::decode(words[n], paired_function(n), tool::profile(program.cpu)); }
};
inline PairedGuest& guest() { static PairedGuest g; return g; }

inline void put(PPCContext& c, const Floats& s) {
    for (int n = 0; n < 32; ++n) { c.f[n].u64 = s.f[n][0]; c.f[n].ps1_u64 = s.f[n][1]; }
    PPCCRRegister* const cr[8] = {&c.cr0, &c.cr1, &c.cr2, &c.cr3, &c.cr4, &c.cr5, &c.cr6, &c.cr7};
    for (uint32_t n = 0; n < 8; ++n) cr[n]->set(s.field(n));
    if (ppc_read_fpscr(c) != s.fpscr) ppc_write_fpscr(c, s.fpscr, ~0u);
}
inline Floats get(const PPCContext& c) {
    Floats s;
    for (int n = 0; n < 32; ++n) { s.f[n][0] = c.f[n].u64; s.f[n][1] = c.f[n].ps1_u64; }
    const PPCCRRegister* const cr[8] = {&c.cr0, &c.cr1, &c.cr2, &c.cr3, &c.cr4, &c.cr5, &c.cr6, &c.cr7};
    for (uint32_t n = 0; n < 8; ++n) s.set_field(n, cr[n]->get());
    s.fpscr = ppc_read_fpscr(c);
    return s;
}
inline void rest_mode() { ppc_write_fpscr(guest().ctx, 0, ~0u); }       // the host as the harness wants it

// Whether what the code left is what the model says, with the freedom the model gives for the halves of the register `to` (32: none was written).
inline bool same(const Floats& expected, const Floats& found, uint32_t to, const Match (&match)[2]) {
    if (expected.cr != found.cr || expected.fpscr != found.fpscr) return false;
    for (uint32_t n = 0; n < 32; ++n)
        for (int h = 0; h < 2; ++h) {
            if (expected.f[n][h] == found.f[n][h]) continue;
            if (n != to || match[h] == Match::Bits || (match[h] == Match::AnyNaN && !is_nan(found.f[n][h]))) return false;
        }
    return true;
}

inline void report(const tool::Insn& i, const Floats& before, const Floats& expected, const Floats& found) {
    ++nue_test::failures();
    static int shown;
    if (++shown > 60) return;
    const auto pair = [&](const char* name, uint32_t n) { std::printf(" %s f%u (%016llx, %016llx)", name, n, (unsigned long long)before.f[n][0], (unsigned long long)before.f[n][1]); };
    std::printf("  FAIL %s, fpscr %08x:", text(i).c_str(), before.fpscr);
    pair("a", i.ra());
    pair("c", i.rc());
    pair("b", i.rb());
    std::printf("\n");
    for (int n = 0; n < 32; ++n)
        for (int h = 0; h < 2; ++h)
            if (expected.f[n][h] != found.f[n][h])
                std::printf("       the %s half of f%d is %016llx, not %016llx\n", h ? "second" : "first", n, (unsigned long long)found.f[n][h], (unsigned long long)expected.f[n][h]);
    if (expected.cr != found.cr) std::printf("       cr is %08x, not %08x\n", found.cr, expected.cr);
    if (expected.fpscr != found.fpscr) std::printf("       fpscr is %08x, not %08x\n", found.fpscr, expected.fpscr);
}

inline uint64_t noise() { static uint64_t s = 0x9E3779B97F4A7C15ull; s ^= s << 13; s ^= s >> 7; s ^= s << 17; return s; }

void arithmetic_against_the_model();                                    // arithmetic.cpp
void every_instruction_is_told_apart();
void known_results();                                                   // known.cpp
void the_second_half();
void matrix_product();
void rounding_modes_in_a_row();
void locked_cache();

}  // namespace nue::legacy::ppc::test
