// The registers that the passes keep in locals, as sets. One bit stands for what is copied in one piece: on the 750 family the two halves of a floating-point
// register are apart, because double-precision code writes the first and leaves the second, and of XER the carry is apart from the rest, because nearly every
// comparison reads SO and nobody writes it.
#pragma once
#include "recomp/unit.hpp"

#include <bit>
#include <string>
#include <string_view>

namespace nue::legacy::ppc::tool::passes {

// Vector registers and second halves share their numbers: no processor has both.
inline constexpr uint32_t kGpr = 0, kFpr = 32, kVr = 64, kHalf = 64, kCr = 96, kXerSo = 104, kXerCa = 105, kCtr = 106, kLr = 107;

struct Regs {
    uint64_t lo = 0, hi = 0;
    constexpr bool any() const { return (lo | hi) != 0; }
    constexpr bool has(uint32_t n) const { return ((n < 64 ? lo >> n : hi >> (n - 64)) & 1) != 0; }
    constexpr bool holds(const Regs& o) const { return (o.lo & ~lo) == 0 && (o.hi & ~hi) == 0; }
    constexpr int count() const { return std::popcount(lo) + std::popcount(hi); }
    constexpr bool operator==(const Regs&) const = default;
    constexpr Regs& operator|=(const Regs& o) { lo |= o.lo; hi |= o.hi; return *this; }
    friend constexpr Regs operator|(Regs a, const Regs& b) { return a |= b; }
    friend constexpr Regs operator&(const Regs& a, const Regs& b) { return {a.lo & b.lo, a.hi & b.hi}; }
    friend constexpr Regs operator-(const Regs& a, const Regs& b) { return {a.lo & ~b.lo, a.hi & ~b.hi}; }
};
constexpr Regs one(uint32_t n) { return n < 64 ? Regs{uint64_t(1) << n, 0} : Regs{0, uint64_t(1) << (n - 64)}; }
constexpr Regs range(uint32_t first, uint32_t last) {
    Regs s;
    for (uint32_t n = first; n <= last; ++n) s |= one(n);
    return s;
}
template <class F> void each(const Regs& s, F f) {
    for (uint64_t rest = s.lo; rest; rest &= rest - 1) f(uint32_t(std::countr_zero(rest)));
    for (uint64_t rest = s.hi; rest; rest &= rest - 1) f(64 + uint32_t(std::countr_zero(rest)));
}
inline constexpr Regs kFloats = range(kFpr, kFpr + 31) | range(kVr, kVr + 31);         // whose results depend on the host's mode
inline constexpr Regs kSystemCall = one(kGpr) | range(kGpr + 3, kGpr + 12);            // r0, r3-r12: number, arguments and results of `sc`

// The calling convention, as far as it says something that the code does not show.
struct Abi {
    Regs all;           // everything that can be a local: not r1, r2 and r13, which belong to the thread or the module
    Regs kept;          // a function gives them back as it found them: r14-r31, f14-f31 (both halves), v20-v31, CR2-CR4
    Regs arguments;     // what a function nobody knows may read. With CR1: the caller of a variadic function says there whether it passes floats
    Regs results;       // what a caller nobody knows may read afterwards
    Regs scratch() const { return all - kept; }
};
Abi abi(const Profile& cpu);
Regs chosen(const Unit& unit);          // what the options make locals

// "ctx.r3 = r3; ctx.cr0 = cr0; " for "ctx." and "": what stands before the names of both sides.
std::string copies(const Profile& cpu, const Regs& set, std::string_view to, std::string_view from);
// One line per variable that `set` has a part of. What is in `loaded` begins with its value in the context.
std::string declarations(const Profile& cpu, const Regs& set, const Regs& loaded);
// Every variable that `set` has a part of: f(type, name, all its bits).
template <class F> void variables(const Profile& cpu, const Regs& set, F f) {
    const auto numbered = [&](const char* type, char letter, uint32_t first, bool halves) {
        for (uint32_t n = 0; n < 32; ++n) {
            const Regs whole = halves ? one(first + n) | one(kHalf + n) : one(first + n);
            if ((set & whole).any()) f(type, letter + std::to_string(n), whole);
        }
    };
    numbered("PPCRegister", 'r', kGpr, false);
    numbered(cpu.paired ? "PPCFRegister" : "PPCRegister", 'f', kFpr, cpu.paired);
    if (!cpu.paired) numbered("PPCVRegister", 'v', kVr, false);
    for (uint32_t n = 0; n < 8; ++n) if (set.has(kCr + n)) f("PPCCRRegister", "cr" + std::to_string(n), one(kCr + n));
    if ((set & (one(kXerSo) | one(kXerCa))).any()) f("PPCXERRegister", std::string("xer"), one(kXerSo) | one(kXerCa));
    if (set.has(kCtr)) f("PPCRegister", std::string("ctr"), one(kCtr));
}
std::string names(const Profile& cpu, const Regs& set);     // "r3 r31 cr2", for messages

}  // namespace nue::legacy::ppc::tool::passes
