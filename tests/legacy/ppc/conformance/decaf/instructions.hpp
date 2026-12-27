// The instructions that decaf-emu's test program ran on a Wii U: its registers are r3 to r6, f1 to f4, the third field of the condition register and the bits from 8 on,
// taken in the order in which the instruction reads them, and the result goes to the next one. Written down as text, for the recompiler's assembler.
#pragma once
#include <string>
#include <vector>

namespace nue::legacy::ppc::test {

inline std::vector<std::string> recorded_instructions() {
    std::vector<std::string> all;
    const auto each = [&](std::initializer_list<const char*> names, const std::string& operands) { for (const char* n : names) all.push_back(n + operands); };
    each({"add", "addc", "adde", "subf", "subfc", "subfe", "mullw", "mulhw", "mulhwu", "divw", "divwu", "and", "andc", "or", "orc", "xor", "nand", "nor", "eqv", "slw", "srw", "sraw"},
         " r5, r3, r4");
    each({"addme", "addze", "subfme", "subfze", "neg", "extsb", "extsh", "cntlzw"}, " r4, r3");
    for (const int v : {0, 1, -1, -32768, 32767, 53, 4660, -30875}) {
        const std::string is_signed = std::to_string(v), is_unsigned = std::to_string(v & 0xFFFF);
        each({"addi", "addic", "addic.", "subfic", "mulli"}, " r4, r3, " + is_signed);
        each({"addis", "andi.", "andis.", "ori", "oris", "xori", "xoris"}, " r4, r3, " + is_unsigned);
        all.push_back("cmpi cr2, 0, r3, " + is_signed);
        all.push_back("cmpli cr2, 0, r3, " + is_unsigned);
    }
    each({"cmp", "cmpl"}, " cr2, 0, r3, r4");
    each({"crand", "crandc", "creqv", "crnand", "crnor", "cror", "crorc", "crxor"}, " 10, 8, 9");
    const char* const amounts[] = {"0", "15", "23", "31"};
    for (const char* first : amounts) {
        all.push_back(std::string("srawi r4, r3, ") + first);
        for (const char* last : amounts) {
            const std::string mask = std::string(", ") + first + ", " + last;
            all.push_back("rlwnm r5, r3, r4" + mask);
            for (const char* n : amounts) {
                all.push_back(std::string("rlwinm r4, r3, ") + n + mask);
                all.push_back(std::string("rlwimi r5, r3, ") + n + mask);
            }
        }
    }
    each({"fabs", "fnabs", "fneg", "fmr", "frsp", "fctiw", "fctiwz", "fres"}, " f2, f1");
    each({"fadd", "fadds", "fsub", "fsubs", "fmul", "fmuls", "fdiv", "fdivs"}, " f3, f1, f2");
    each({"fmadd", "fmadds", "fmsub", "fmsubs", "fnmadd", "fnmadds", "fnmsub", "fnmsubs", "fsel"}, " f4, f1, f3, f2");
    return all;
}

}  // namespace nue::legacy::ppc::test
