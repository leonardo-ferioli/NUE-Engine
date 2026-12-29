// The cases of Dynarmic's tests (cases.inc) as data: programs of a few words, and for each of them what stands in the registers before and after.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace known_test {

struct Step {
    enum Kind { X, V, Address, Bytes, Long, Flags, Fpcr, Fpsr, Saturated } kind;
    uint32_t index = 0;                 // of the register. Saturated: the register that FPSR was read into, 32: FPSR itself
    uint64_t low = 0, high = 0;         // V: both halves. Address, Bytes, Long: `low` is an address of Dynarmic's test, which run.cpp puts into its own memory
    std::string text;                   // Bytes
};
struct Run {
    std::string name;
    std::vector<Step> before, after;

    Run& x(uint32_t n, uint64_t value) { return set({Step::X, n, value, 0, {}}); }                      // 31: the stack pointer
    Run& v(uint32_t n, uint64_t low, uint64_t high) { return set({Step::V, n, low, high, {}}); }
    Run& address(uint32_t n, uint64_t value) { return set({Step::Address, n, value, 0, {}}); }
    Run& bytes(uint64_t at, const char* text) { return set({Step::Bytes, 0, at, 0, text}); }
    Run& flags(uint64_t value) { return set({Step::Flags, 0, value, 0, {}}); }                          // as PSTATE has them, from bit 28 on
    Run& fpcr(uint64_t value) { return set({Step::Fpcr, 0, value, 0, {}}); }
    Run& fpsr(uint64_t value) { return set({Step::Fpsr, 0, value, 0, {}}); }
    Run& want_x(uint32_t n, uint64_t value) { return want({Step::X, n, value, 0, {}}); }
    Run& want_v(uint32_t n, uint64_t low, uint64_t high) { return want({Step::V, n, low, high, {}}); }
    Run& want_address(uint32_t n, uint64_t value) { return want({Step::Address, n, value, 0, {}}); }
    Run& want_bytes(uint64_t at, const char* text) { return want({Step::Bytes, 0, at, 0, text}); }
    Run& want_long(uint64_t at, uint64_t value) { return want({Step::Long, 0, at, value, {}}); }
    Run& want_flags(uint64_t value) { return want({Step::Flags, 0, value, 0, {}}); }
    Run& want_fpsr(uint64_t value) { return want({Step::Fpsr, 0, value, 0, {}}); }
    Run& want_saturated(uint32_t n, uint64_t value) { return want({Step::Saturated, n, value, 0, {}}); }
private:
    Run& set(Step s) { before.push_back(std::move(s)); return *this; }
    Run& want(Step s) { after.push_back(std::move(s)); return *this; }
};
struct Program {
    std::string name;
    std::vector<uint32_t> words;
    std::vector<Run> runs;
};
struct LeftOut { std::string name; uint32_t count; std::string why; };
struct Cases {
    std::vector<Program> programs;
    std::vector<LeftOut> left_out;
    uint32_t places = 0;                // checks of where a program ended: a function returns

    Cases();
};

}  // namespace known_test
