// What the guest of the interrupts, which is PowerPC code, and its test agree on.
#pragma once
#include <cstdint>

inline constexpr uint32_t kNotes = 0x80010000;                  // what the handlers write: below, by offset
inline constexpr int kNumber = 0, kContextSeen = 4, kMsrSeen = 8, kCalls = 12, kFlag = 16, kInside = 20, kDeepest = 24, kTicks = 28, kStackSeen = 32;
inline constexpr uint32_t kAcknowledge = 0xCC002030;            // a register of the test's video interface
