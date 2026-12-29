// The cases of the program that make_guest.cpp writes, in the order of its first switch.
#pragma once
#include <cstdint>

namespace nue::legacy::cell_spu::test {

enum Case : uint32_t {
    kLinks, kIndirect, kAbsoluteTable, kRelativeTable, kTails, kRecursion, kConstantTarget, kConditional, kAbsolute, kNestedStop, kChannels, kInterrupts, kEventCall, kSync, kDeep, kDeepPair, kHalts,
    kCases,
    kPoll = kCases, kEndless, kStandsStill,         // these three wait for another thread
    kAll,
};
inline constexpr const char* kCaseNames[kAll] = {"links", "indirect", "absolute table", "relative table", "tails", "recursion", "constant target", "conditional", "absolute", "nested stop", "channels",
                                                 "interrupts", "event call", "sync", "deep", "deep pair", "halts", "poll", "endless", "stands still"};
inline constexpr uint32_t kEntry = 0x80, kFlag = 0x20000;           // where the program begins; the quadword that kPoll looks at
inline constexpr uint32_t kGoesOnBelow = 0x80, kEnd = 0x100;        // stops: the host lets the program go on after the small ones by itself; the last one of every case

}  // namespace nue::legacy::cell_spu::test
