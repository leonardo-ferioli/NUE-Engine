// The recorded cases of third_party/singlesteptests/cases.bin: 64 instructions out of each file of SingleStepTests/ARM7TDMI, which make_cases.py picked. Each has the whole
// state of an ARM7TDMI before and after it, and what went over the bus.
#pragma once
#include "suites/a32/state.hpp"

#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace single_step {

struct Transfer { uint32_t kind, bytes, address, data, cycle, access; };        // kind: 0 a fetch, 1 a load, 2 a store. The address as the instruction computed it
struct Case {
    uint32_t file = 0, number = 0;                                              // number: within the file
    uint32_t word = 0, address = 0;
    arm_suite::State before, after;                                             // r15 is the address of the instruction, and of the one that comes next
    std::vector<Transfer> transfers;                                            // without the fetches
};
struct Cases {
    std::vector<std::string> files;
    std::vector<Case> all;
};
bool read(const char* path, Cases& cases);                                      // says on stderr what is wrong

// Why a case is not run, or null. Two sorts of reasons, asides.cpp has them all.
struct Aside {
    const char* what;
    bool recording;         // true: the data are wrong there. False: ARM's manual leaves it open, and NUE does not follow the processor on purpose
    const char* why;
};
const Aside* aside(const Case& c);
std::span<const Aside> asides();

}  // namespace single_step
