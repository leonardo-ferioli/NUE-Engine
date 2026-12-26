// The host program of a test: what generated code asks of its host, over the run time (nue::legacy_x64), and a guest thread to run it on. Include it in one file.
// A trap is a C++ exception here, so that a test can see it.
#pragma once
#include "nue_legacy/x64/runtime.hpp"

#include <cstdint>
#include <memory>
#include <string>

namespace nue::x64test {

struct Trap { uint64_t address; std::string why; };
inline uint64_t g_ticks = 1000, g_system_calls = 0;

// Registers, a stack of 256 KiB and the way in. Results stay in `c`.
class Guest {
public:
    explicit Guest(legacy::x64::Abi abi = legacy::x64::Abi::SysV) : abi_(abi), stack_(new uint8_t[kStack]) {
        legacy::x64::reset_context(abi, c, (reinterpret_cast<uint64_t>(stack_.get()) + kStack - 256) & ~uint64_t(15));
    }
    template <class... A> uint64_t call(uint64_t target, A... arguments) {
        const uint64_t words[sizeof...(A) + 1] = {static_cast<uint64_t>(arguments)...};
        return legacy::x64::enter(abi_, c, target, words, sizeof...(A));
    }
    X64Context c;

private:
    static constexpr size_t kStack = 256 << 10;
    legacy::x64::Abi abi_;
    std::unique_ptr<uint8_t[]> stack_;
};

}  // namespace nue::x64test

void x64_call(X64Context& c, uint64_t target) { nue::legacy::x64::call(c, target); }
void x64_trap(X64Context&, uint64_t address, const char* why) { throw nue::x64test::Trap{address, why}; }
void x64_cpuid(X64Context& c) { nue::legacy::x64::cpuid_jaguar(c); }
uint64_t x64_rdtsc() { return nue::x64test::g_ticks += 100; }
void x64_syscall(X64Context& c) { ++nue::x64test::g_system_calls; c.cf = 0; c.r[X64_RAX] += 1000; }
void x64_unhandled(X64Context&, uint32_t code, const char* type, const char* why) { throw nue::x64test::Trap{code, std::string(type ? type : "") + ": " + why}; }
