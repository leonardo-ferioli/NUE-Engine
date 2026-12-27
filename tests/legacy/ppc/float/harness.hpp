// What the programs of these tests share: the guest, one thread of it, its registers as the model sees them. The generated header comes first.
#pragma once
#include "guest.h"
#include "float/list.hpp"
#include "float/reference.hpp"
#include "nue_legacy/ppc/guest.hpp"
#include "nue_test.h"

#include <cstdio>
#include <string>
#include <type_traits>

namespace nue::legacy::ppc::test {

inline constexpr bool kCell = std::is_same_v<PPCContext, PPCContextCell>;
inline constexpr Cpu kCpu = kCell ? Cpu::Cell : Cpu::Gekko;
#if defined(NUE_FLOAT_EXACT)
inline constexpr bool kExact = true;
#else
inline constexpr bool kExact = false;
#endif
#if defined(__x86_64__) || defined(_M_X64)
inline constexpr bool kFlushesOperands = false;                         // what the host does while FPSCR[NI] makes denormal results 0
#else
inline constexpr bool kFlushesOperands = true;
#endif

struct Guest {
    Program program;
    PPCFunctionTable table{ppc_miss(static_cast<const PPCContext*>(nullptr))};
    PPCContext ctx;
    alignas(16) uint8_t memory[64] = {};                                // at guest address 0
    FloatWords list{kCpu};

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
        return 0;
    }
    void call(uint32_t address) { ppc_call(ctx, memory, address); }
    tool::Insn insn(size_t n) const { return tool::decode(list.words[n], float_function(n), tool::profile(kCpu)); }
};
inline Guest& guest() { static Guest g; return g; }

inline uint64_t second_half(const PPCRegister&) { return 0; }
inline uint64_t second_half(const PPCFRegister& r) { return r.ps1_u64; }
inline void set_second_half(PPCRegister&, uint64_t) {}
inline void set_second_half(PPCFRegister& r, uint64_t v) { r.ps1_u64 = v; }

inline void put(PPCContext& c, const Floats& s) {
    for (int n = 0; n < 32; ++n) { c.f[n].u64 = s.f[n][0]; set_second_half(c.f[n], s.f[n][1]); }
    PPCCRRegister* const cr[8] = {&c.cr0, &c.cr1, &c.cr2, &c.cr3, &c.cr4, &c.cr5, &c.cr6, &c.cr7};
    for (uint32_t n = 0; n < 8; ++n) cr[n]->set(s.field(n));
    if (ppc_read_fpscr(c) != s.fpscr) ppc_write_fpscr(c, s.fpscr, ~0u);
}
inline Floats get(const PPCContext& c) {
    Floats s;
    for (int n = 0; n < 32; ++n) { s.f[n][0] = c.f[n].u64; s.f[n][1] = second_half(c.f[n]); }
    const PPCCRRegister* const cr[8] = {&c.cr0, &c.cr1, &c.cr2, &c.cr3, &c.cr4, &c.cr5, &c.cr6, &c.cr7};
    for (uint32_t n = 0; n < 8; ++n) s.set_field(n, cr[n]->get());
    s.fpscr = ppc_read_fpscr(c);
    return s;
}
inline void rest_mode() { ppc_write_fpscr(guest().ctx, 0, ~0u); }       // the host as the harness wants it

// Whether what the code left is what the model says, with the freedom the model gives for the register `to`.
inline bool same(const Floats& expected, const Floats& found, uint32_t to, Match match) {
    if (expected.cr != found.cr || expected.fpscr != found.fpscr) return false;
    for (uint32_t n = 0; n < 32; ++n) {
        const bool equal = expected.f[n][0] == found.f[n][0] && expected.f[n][1] == found.f[n][1];
        if (equal || (n == to && match == Match::Nothing)) continue;
        if (n != to || match != Match::AnyNaN || !is_nan(found.f[n][0])) return false;
        if (expected.f[n][0] == expected.f[n][1] ? found.f[n][1] != found.f[n][0] : found.f[n][1] != expected.f[n][1]) return false;         // the half that is not written stays
    }
    return true;
}

inline void report(const tool::Insn& i, const Floats& before, const Floats& expected, const Floats& found) {
    ++nue_test::failures();
    static int shown;
    if (++shown > 60) return;
    std::printf("  FAIL %s, fpscr %08x: f%u %016llx, f%u %016llx, f%u %016llx\n", text(i).c_str(), before.fpscr, i.ra(), (unsigned long long)before.f[i.ra()][0], i.rb(),
                (unsigned long long)before.f[i.rb()][0], i.rc(), (unsigned long long)before.f[i.rc()][0]);
    for (int n = 0; n < 32; ++n)
        for (int h = 0; h < 2; ++h)
            if (expected.f[n][h] != found.f[n][h])
                std::printf("       f%d%s is %016llx, not %016llx\n", n, h ? " (second half)" : "", (unsigned long long)found.f[n][h], (unsigned long long)expected.f[n][h]);
    if (expected.cr != found.cr) std::printf("       cr is %08x, not %08x\n", found.cr, expected.cr);
    if (expected.fpscr != found.fpscr) std::printf("       fpscr is %08x, not %08x\n", found.fpscr, expected.fpscr);
}

inline uint64_t noise() { static uint64_t s = 0x9E3779B97F4A7C15ull; s ^= s << 13; s ^= s >> 7; s ^= s << 17; return s; }

void arithmetic_against_the_model();                                    // arithmetic.cpp
void status_against_the_model();                                        // status.cpp
void known_results();                                                   // known.cpp
void the_host_and_its_modes();                                          // modes.cpp

}  // namespace nue::legacy::ppc::test
