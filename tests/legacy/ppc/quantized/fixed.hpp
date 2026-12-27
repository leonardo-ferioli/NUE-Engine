// One guest recompiled twice, as "on" and as "off": with static_gqr, where the code names the formats of the GQRs that nobody writes, and without. fixed_run.cpp runs
// both and compares what they leave.
//
// GQR1 and GQR6 are written by the guest. The others keep what the system gave them, which the configuration says: kSystemGqr, the same numbers as in on.toml.
#pragma once
#include <cstdint>

inline constexpr uint32_t kFixedCode = 0x80003100, kFixedPipe = 0xCC008000, kFixedSlow = 0xC0000000;
inline constexpr uint32_t kSystemGqr[8] = {0, 0, 0x00040004, 0x3D050806, 0x04060007, 0x0A070A07, 0, 0x05020103};
inline constexpr bool kWrittenGqr[8] = {false, true, false, false, false, false, true, false};
