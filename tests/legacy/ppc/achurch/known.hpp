// The failures that are expected, each with its reason. A failure that is not here fails the test, and so does an entry that no longer fails.
#pragma once
#include <cstdint>

namespace nue::legacy::ppc::test {

enum class Why : uint8_t {
    Refused,            // the word has reserved bits set; the recompiler's table has no such instruction
    Enabled,            // an exception is enabled in FPSCR: the console leaves the register alone, and here the result is written (float/README.md, 5)
    NaN,                // without exact_single: which NaN comes out, and its sign (float/README.md, 1; altivec/README.md, 1)
    NoSingle,           // without exact_single: a single-precision or paired instruction on a number that no single holds (float/README.md, 2; paired/README.md, 2)
    Halves,             // a paired instruction on what a double-precision one left in the register: the processor remembers more than its bits (paired/README.md, 7)
    Reservation,        // stwcx. to another address than lwarx: here it succeeds only where the same value lies (integer/README.md)
    Status,             // cell-ppu.s: FPSCR is looked at directly, or CR1 after a form with a dot. No operation sets a status bit here (float/README.md, 5)
};
inline const char* text_of(Why why) {
    switch (why) {
        case Why::Refused: return "a word with reserved bits set, which the recompiler refuses";
        case Why::Enabled: return "an enabled exception, which does not come here";
        case Why::NaN: return "which NaN, without exact_single";
        case Why::NoSingle: return "an operand that no single holds, without exact_single";
        case Why::Halves: return "a double in a paired instruction";
        case Why::Reservation: return "a reservation of another address";
        case Why::Status: return "a status bit of FPSCR, which no operation sets here";
    }
    return "";
}
// Without exact_single the arithmetic is the host's, and each kind of host is wrong in places where the other one is right (README.md, "The two hosts").
enum class Host : uint8_t { Any, X64, Arm64 };
#if defined(__aarch64__) || defined(_M_ARM64)
constexpr Host kThisHost = Host::Arm64;
#else
constexpr Host kThisHost = Host::X64;
#endif

struct KnownFailure {
    uint32_t at, word;                                                  // `at`: from the start of the routine
    Why why;
    Host host = Host::Any;
    constexpr bool here() const { return host == Host::Any || host == kThisHost; }
};

}  // namespace nue::legacy::ppc::test
