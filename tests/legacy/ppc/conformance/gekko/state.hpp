// One processor of the 750 family as both sides of the comparison see it: the recompiled code, and pureikyubu's interpreter.
#pragma once
#include <cstdint>

namespace nue::legacy::ppc::test {

inline constexpr uint32_t kMemoryBytes = 0x1000;                        // guest memory, from address 0 on
inline constexpr uint32_t kWindow = 0x400, kWindowEnd = 0x600;          // the part that the instructions reach
inline constexpr uint32_t kTimeHigh = 0x12345678, kTimeLow = 0x9ABCDEF0;        // the time base stands still

enum Event : uint32_t { kNoEvent = 0, kSystemCall = 1, kTrap = 2 };

// Special registers that belong to the machine and not to the program: the recompiled code asks the bridge for them.
inline constexpr uint32_t kBridgeSprs[] = {18, 19, 22, 1013};           // DSISR, DAR, DEC, DABR
inline constexpr uint32_t kBridgeSprCount = 4;

struct State {
    uint32_t r[32] = {};
    uint64_t f[32][2] = {};
    uint32_t cr = 0, xer = 0, fpscr = 0, lr = 0, ctr = 0, msr = 0, hid2 = 0;
    uint32_t gqr[8] = {}, srr[2] = {}, sprg[4] = {}, bridge[kBridgeSprCount] = {};
    uint32_t reserved = 0, reserved_address = 0;                        // lwarx was there, and where
    uint32_t event = kNoEvent;
};

}  // namespace nue::legacy::ppc::test
