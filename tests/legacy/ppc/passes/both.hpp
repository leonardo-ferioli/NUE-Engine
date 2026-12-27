// Two machines with the same guest, one without the passes and one with them, compared after every call.
#pragma once
#include "plain.h"
#if defined(NUE_PASSES_LOST)            // `fast` once more, with copies that can be left out one by one (lose_copies.cpp)
#include "lost.h"
#define NUE_SECOND_MODULE lost_module
#else
#include "fast.h"
#define NUE_SECOND_MODULE fast_module
#endif

#include "flow/machine.hpp"
#include "nue_test.h"
#include "passes/places.hpp"

#include <bit>

namespace nue::legacy::ppc::test {

inline constexpr bool kCell = std::is_same_v<PPCContext, PPCContextCell>;
inline uint64_t second_half(const PPCRegister&) { return 0; }
inline uint64_t second_half(const PPCFRegister& r) { return r.ps1_u64; }
inline void set_second_half(PPCRegister&, uint64_t) {}
inline void set_second_half(PPCFRegister& r, uint64_t v) { r.ps1_u64 = v; }

template <class C, class F> void each_vector(C& c, uint32_t first, uint32_t end, F f) { if constexpr (requires { c.v; }) for (uint32_t n = first; n < end; ++n) f(c.v[n], n); }

// What a function gives back: a number for each that no other thread of this test has.
inline void mark_kept(PPCContext& c) {
    for (uint32_t n = 13; n < 32; ++n) c.r[n].u64 = kCell ? 0x1111111100000000ull * (n & 7) + 0x700 + n : 0x700 + n;
    for (uint32_t n = 14; n < 32; ++n) { c.f[n].f64 = 100.5 + n; set_second_half(c.f[n], 0x4000000000000000ull + (uint64_t(n) << 32)); }
    each_vector(c, 20, 32, [](PPCVRegister& v, uint32_t n) { for (uint32_t k = 0; k < 4; ++k) v.u32[k] = n * 1000 + k; });
    c.cr2.set(5);
    c.cr3.set(2);
    c.cr4.set(9);
    c.r2.u64 = 0x222;
    c.r13.u64 = kData;
}
// What a call may lose, as nobody left it: a function that reads one of these reads the same on both machines.
inline void mark_scratch(PPCContext& c) {
    for (uint32_t n = 0; n < 13; ++n) if (n != 1 && n != 2) c.r[n].u64 = 0x5C5C0000u + n;
    for (uint32_t n = 0; n < 14; ++n) { c.f[n].f64 = 7.25 + n; set_second_half(c.f[n], std::bit_cast<uint64_t>(-3.5 - n)); }
    each_vector(c, 0, 20, [](PPCVRegister& v, uint32_t n) { for (uint32_t k = 0; k < 4; ++k) v.u32[k] = 0x40000000 + n * 256 + k; });
    for (PPCCRRegister* cr : {&c.cr0, &c.cr1, &c.cr5, &c.cr6, &c.cr7}) cr->set(6);
    c.xer.set(0);
    c.ctr.u64 = 3;
}
// As text, so that a difference can be read.
inline std::string kept(const PPCContext& c) {
    std::string s;
    char part[96];
    const auto put = [&](const char* name, uint32_t n, uint64_t a, uint64_t b) { std::snprintf(part, sizeof part, "%s%u %llx %llx\n", name, n, (unsigned long long)a, (unsigned long long)b); s += part; };
    for (uint32_t n = 13; n < 32; ++n) put("r", n, kCell ? c.r[n].u64 : c.r[n].u32, 0);
    for (uint32_t n = 14; n < 32; ++n) put("f", n, c.f[n].u64, second_half(c.f[n]));
    each_vector(c, 20, 32, [&](const PPCVRegister& v, uint32_t n) { put("v", n, v.u64[0], v.u64[1]); });
    put("r", 1, c.r1.u32, c.r2.u32);
    put("cr2-4 ", 0, c.cr2.get() << 8 | c.cr3.get() << 4 | c.cr4.get(), 0);
    return s;
}
inline void show_difference(const std::string& a, const std::string& b) {
    for (size_t x = 0, y = 0; x < a.size() && y < b.size();) {
        const size_t p = a.find('\n', x), q = b.find('\n', y);
        if (a.substr(x, p - x) != b.substr(y, q - y)) std::printf("       %s, and with the passes %s\n", a.substr(x, p - x).c_str(), b.substr(y, q - y).c_str());
        x = p + 1;
        y = q + 1;
    }
}

struct Both {
    Machine plain, fast;
    bool open(char** argv) {
        const std::filesystem::path folder = argv[1];
        if (!plain.open(folder / "plain", plain_module) || !fast.open(folder / "fast", NUE_SECOND_MODULE)) return false;
        for (Machine* m : {&plain, &fast}) if (!m->program.find(kData) && NUE_FAILED(m->memory->commit(kData, kDataBytes, kPageReadWrite))) return false;
        return true;
    }
    template <class F> void each(F f) { f(plain); f(fast); }
    // Calls a function on both. The host's rounding mode is what each thread left, or was told.
    bool run(uint32_t address, uint64_t r3 = 0, uint64_t r4 = 0, uint64_t r5 = 0, uint64_t r6 = 0) {
        each([&](Machine& m) {
            PPCFPSCRRegister::setcsr(m.ctx.fpscr.csr);
            ppc_write_fpscr(m.ctx, 0, ~0u);
            mark_kept(m.ctx);
            mark_scratch(m.ctx);
            m.run(address, r3, r4, r5, r6);
            ppc_write_fpscr(m.ctx, 0, ~0u);
        });
        return plain.ctx.r3.u32 == fast.ctx.r3.u32;
    }
    bool same_memory(uint32_t address, uint32_t bytes) const { return std::memcmp(plain.base + address, fast.base + address, bytes) == 0; }
    bool same_kept(const char* what) const {
        const std::string a = kept(plain.ctx), b = kept(fast.ctx);
        if (a == b) return true;
        std::printf("  %s: registers of the caller\n", what);
        show_difference(a, b);
        return false;
    }
};

// Numbers at random, the same every time.
struct Noise {
    uint64_t state = 0x9E3779B97F4A7C15ull;
    uint64_t next() { state ^= state << 13; state ^= state >> 7; state ^= state << 17; return state; }
};

}  // namespace nue::legacy::ppc::test
