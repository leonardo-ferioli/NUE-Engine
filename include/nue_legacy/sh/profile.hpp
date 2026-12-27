// The two processors of the family: the SH7604 of the Saturn (SH-2) and the SH7091 of the Dreamcast (SH-4). Every SH-2 instruction means the same on the SH-4, which has more of them.
#pragma once

#include <cstdint>

namespace nue::legacy::sh {

enum class Profile : uint8_t { none, sh2, sh4, count };

inline constexpr const char* profile_name(Profile p) {
    constexpr const char* names[] = {"", "sh2", "sh4"};
    return p < Profile::count ? names[unsigned(p)] : "";
}
inline constexpr bool big_endian(Profile p) { return p == Profile::sh2; }          // data and instruction words

// Status register. T, S, Q and M are kept apart from the rest (context.hpp).
inline constexpr uint32_t kSrT = 1u << 0, kSrS = 1u << 1, kSrMask = 0xFu << 4, kSrQ = 1u << 8, kSrM = 1u << 9, kSrFd = 1u << 15, kSrBl = 1u << 28, kSrRb = 1u << 29, kSrMd = 1u << 30;
inline constexpr uint32_t kSrSeparate = kSrT | kSrS | kSrQ | kSrM;
inline constexpr uint32_t sr_bits(Profile p) { return p == Profile::sh4 ? 0x700083F3u : 0x000003F3u; }       // the ones that exist

// Floating point status and control (SH-4).
inline constexpr uint32_t kFpscrRound = 3, kFpscrDn = 1u << 18, kFpscrPr = 1u << 19, kFpscrSz = 1u << 20, kFpscrFr = 1u << 21, kFpscrBits = 0x003FFFFF;

}  // namespace nue::legacy::sh
