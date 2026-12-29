// What the title of this test and its host program agree on: the table the program fills in, and the numbers its files begin with. make_first.cpp writes code
// that uses them, run_first.cpp works the same results out in C++.
#pragma once
#include <cstddef>
#include <cstdint>

namespace first_title {

struct Results {                         // in the data of the program, exported as "results"
    uint64_t arguments;                  // argc
    uint64_t sums[2];                    // helper_sum(kAddend, first_character), called twice
    uint64_t before, after;              // sceKernelGetProcessTime around the sleep
    uint32_t first_character;            // of argv[0]
    uint32_t own, zero;                  // the program's thread-local variables, after kOwnAdded was added to the first
    uint32_t pointed;                    // scale(kScaled), which only a pointer in the data leads to
    int32_t slept, clock;                // what sceKernelUsleep(kSleep) and sceKernelClockGettime(kWrongClock, ...) answered
    uint32_t code;                       // what the entry point returns
    uint32_t unused;                     // nobody writes here
};
static_assert(sizeof(Results) == 72);
inline constexpr uint8_t kUntouched = 0xEE;                              // every byte of the table in the file

// The program.
inline constexpr uint32_t kAddend = 40, kScaled = 6, kSleep = 1000, kWrongClock = 99;
inline constexpr uint32_t kOwn = 21000, kOwnAdded = 5;                   // its thread-local variable starts as kOwn; the one behind it is not in the file: 0

// The helper: helper_sum(a, b) = a + 3 * b + calls + large + started, and one is added to `calls`.
inline constexpr uint32_t kHelperCalls = 7000;                           // thread-local
inline constexpr uint64_t kHelperLarge = 300'000'000'000;                // thread-local
inline constexpr uint32_t kHelperStarted = 500;                          // in its data, 0 until its start has run

}  // namespace first_title
