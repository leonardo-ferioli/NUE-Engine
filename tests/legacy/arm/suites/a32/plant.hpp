// The test of the tests: one error put into generated code on purpose. A suite that still passes with it would pass with the same error in the emitter.
#pragma once
#include <cstdint>
#include <string>

namespace arm_suite {

inline constexpr uint32_t kFaults = 3;
inline const char* fault_name(uint32_t fault) {
    static constexpr const char* kNames[] = {"none", "the carry of a subtraction is the borrow", "a word at an odd address is not turned", "the overflow flag is not written"};
    return fault <= kFaults ? kNames[fault] : "?";
}

// Into the text of a function, or of a file of functions. How often it changed something.
inline size_t plant(std::string& text, uint32_t fault) {
    size_t count = 0;
    const auto replace = [&](const std::string& what, const std::string& with, size_t from, size_t end) {
        const size_t at = text.find(what, from);
        if (at >= end) return;                                                  // also when it is nowhere
        text.replace(at, what.size(), with);
        ++count;
    };
    switch (fault) {
        case 1:                                                                 // `a32_add(a, ~b, 1)`, and in the lines after it what goes to the carry
            for (size_t at = text.find("const A32Sum r = a32_add("); at != std::string::npos; at = text.find("const A32Sum r = a32_add(", at + 1)) {
                const size_t line = text.find('\n', at), end = text.find('}', line);
                if (line == std::string::npos || end == std::string::npos) break;
                if (text.compare(line - 4, 4, " 1);") == 0) replace("c.c = r.carry;", "c.c = !r.carry;", line, end);
            }
            break;
        case 2:
            for (size_t at = text.find("A32_LDR("); at != std::string::npos; at = text.find("A32_LDR(", at)) { text.replace(at, 8, "A32_LD32("); ++count; }
            break;
        case 3:
            for (size_t at = text.find("c.v = r.overflow;"); at != std::string::npos; at = text.find("c.v = r.overflow;", at)) { text.erase(at, 17); ++count; }
            break;
        default: break;
    }
    return count;
}

}  // namespace arm_suite
