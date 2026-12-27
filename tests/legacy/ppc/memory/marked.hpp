// The guest of the marked stores and immediates: where its functions are, for the program that writes it and for the one that runs it.
#pragma once
#include <cstdint>

inline constexpr uint32_t kMarkedCode = 0x80003100, kMarkedStep = 64;           // a function every 64 bytes
enum Marked : uint32_t { kStb, kSth, kStw, kStfs, kStfd, kStwu, kStwx, kStwux, kSthbrx, kStwbrx, kStfiwx, kStmw, kStswi, kStswx, kVertex, kReadRelocated, kWriteRelocated, kLogicRelocated, kMarkedCount };
inline constexpr uint32_t marked_function(Marked m) { return kMarkedCode + m * kMarkedStep; }
inline constexpr uint32_t kRelocatedOffset = 0x9ABC;                            // in section 2: its low half is negative, so the high one is one more
