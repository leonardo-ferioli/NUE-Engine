// The processors that nue_mips_recomp translates. One recompiler, one profile per processor: docs of each in src/legacy/mips/README.md.
#pragma once

#include <cstdint>

namespace nue::legacy::mips {

enum class Profile : uint8_t {
    none,
    r3000a,     // PlayStation: MIPS I, 32 bits, little-endian, load delay, the geometry engine as coprocessor 2
    iop,        // PlayStation 2's I/O processor: the same without coprocessor 2
    vr4300,     // Nintendo 64: MIPS III, 64 bits, big-endian, single and double precision
    r5900,      // PlayStation 2's Emotion Engine: MIPS III and part of IV, 128-bit registers, singles that are not IEEE, VU0 as coprocessor 2
    allegrex,   // PSP: MIPS II with its own additions, 32 bits, little-endian, singles, the VFPU as coprocessor 2
    rsp,        // Nintendo 64's signal processor. Only decoded by the family's tools: src/legacy/n64/rsp runs its programs
    count
};

inline constexpr bool big_endian(Profile p) { return p == Profile::vr4300 || p == Profile::rsp; }
inline constexpr bool has_load_delay(Profile p) { return p == Profile::r3000a || p == Profile::iop; }
inline constexpr bool has_64_bits(Profile p) { return p == Profile::vr4300 || p == Profile::r5900; }
inline const char* profile_name(Profile p) {
    constexpr const char* names[] = {"none", "r3000a", "iop", "vr4300", "r5900", "allegrex", "rsp"};
    return p < Profile::count ? names[unsigned(p)] : "?";
}

}  // namespace nue::legacy::mips
