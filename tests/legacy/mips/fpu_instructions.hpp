// The instructions of coprocessor 1 that take registers and give a register or the condition: one list for the makers of the guests and for the tests that run them. Each one is a function of the guest,
// `<format>_<name>`, for example s_add or d_c_ole.
#pragma once

#include <string>
#include <vector>

namespace fpu_guest {

enum class Kind { arithmetic, one, move, whole, narrow, widen, from_whole, compare };
struct Instruction {
    std::string name;
    unsigned format, function;       // fields of the word
    Kind kind;
    char symbol;                     // of fpu_reference::calculate
    unsigned width, mode;            // of a conversion to a whole number: 32 or 64 bits; 0 to 3, or 4 for the mode in fcr31
};

inline const char* const kConditions[16] = {"f", "un", "eq", "ueq", "olt", "ult", "ole", "ule", "sf", "ngle", "seq", "ngl", "lt", "nge", "le", "ngt"};

inline std::vector<Instruction> instructions(bool nintendo64) {
    std::vector<Instruction> list;
    const std::string rounding[4] = {"round", "trunc", "ceil", "floor"};
    for (const unsigned format : {0x10u, 0x11u}) {
        if (format == 0x11 && !nintendo64) break;
        const std::string f = format == 0x10 ? "s_" : "d_";
        list.push_back({f + "add", format, 0x00, Kind::arithmetic, '+', 0, 0});
        list.push_back({f + "sub", format, 0x01, Kind::arithmetic, '-', 0, 0});
        list.push_back({f + "mul", format, 0x02, Kind::arithmetic, '*', 0, 0});
        list.push_back({f + "div", format, 0x03, Kind::arithmetic, '/', 0, 0});
        list.push_back({f + "sqrt", format, 0x04, Kind::arithmetic, 'r', 0, 0});
        list.push_back({f + "abs", format, 0x05, Kind::one, 'a', 0, 0});
        list.push_back({f + "mov", format, 0x06, Kind::move, 0, 0, 0});
        list.push_back({f + "neg", format, 0x07, Kind::one, 'n', 0, 0});
        for (unsigned m = 0; m < 4; ++m) {
            if (nintendo64) list.push_back({f + rounding[m] + "_l", format, 0x08 + m, Kind::whole, 0, 64, m});
            list.push_back({f + rounding[m] + "_w", format, 0x0C + m, Kind::whole, 0, 32, m});
        }
        list.push_back({f + "cvt_w", format, 0x24, Kind::whole, 0, 32, 4});
        if (nintendo64) {
            list.push_back({f + "cvt_l", format, 0x25, Kind::whole, 0, 64, 4});
            list.push_back(format == 0x11 ? Instruction{f + "cvt_s", format, 0x20, Kind::narrow, 0, 0, 0} : Instruction{f + "cvt_d", format, 0x21, Kind::widen, 0, 0, 0});
        }
        for (unsigned c = 0; c < 16; ++c) list.push_back({f + "c_" + kConditions[c], format, 0x30 + c, Kind::compare, 0, 0, c});
    }
    list.push_back({"w_cvt_s", 0x14, 0x20, Kind::from_whole, 0, 32, 0});
    if (nintendo64) {
        list.push_back({"w_cvt_d", 0x14, 0x21, Kind::from_whole, 0, 32, 1});                    // mode 1: a double comes out
        list.push_back({"l_cvt_s", 0x15, 0x20, Kind::from_whole, 0, 64, 0});
        list.push_back({"l_cvt_d", 0x15, 0x21, Kind::from_whole, 0, 64, 1});
    }
    return list;
}

}  // namespace fpu_guest
