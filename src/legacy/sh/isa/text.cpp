// The text of an instruction, in the spelling of GNU as: for the comments of the generated code, the messages of the tool and listings.
#include "isa/isa.hpp"

#include <cstdio>
#include <cstring>

namespace nue::legacy::sh::isa {

static std::string number(uint32_t v) {
    char t[16];
    std::snprintf(t, sizeof t, v < 10 ? "%u" : "0x%x", v);
    return t;
}

std::string Instruction::text() const {
    if (!valid()) {
        char t[16];
        std::snprintf(t, sizeof t, ".word 0x%04x", word);
        return t;
    }
    const char* p = row(op).text;
    std::string out;
    // Register names of the row: "Rm", "FRn", "DRm", "XDn", "FVm", "Rn_BANK". The pair and vector rows count in twos and fours.
    while (*p) {
        const auto is = [&](const char* word) { return std::strncmp(p, word, std::strlen(word)) == 0; };
        if (is("Rn_BANK") || is("Rm_BANK")) { out += "r" + std::to_string(p[1] == 'n' ? n : m) + "_bank"; p += 7; }
        else if (is("FVn") || is("FVm")) { out += "fv" + std::to_string(4 * (p[2] == 'n' ? n : m)); p += 3; }
        else if (is("DRn") || is("DRm")) { out += "dr" + std::to_string(2 * (p[2] == 'n' ? n : m)); p += 3; }
        else if (is("FRn") || is("FRm")) { out += "fr" + std::to_string(p[2] == 'n' ? n : m); p += 3; }
        else if (is("Rn") || is("Rm")) { out += "r" + std::to_string(p[1] == 'n' ? n : m); p += 2; }
        else if (is("#imm")) { out += "#" + (op == Op::mov_imm || op == Op::add_imm || op == Op::cmp_eq_imm ? std::to_string(simm()) : number(uimm())); p += 4; }
        else if (is("@(disp,PC)")) { out += number(target()); p += 10; }
        else if (is("disp")) { out += number(displacement()); p += 4; }
        else if (is("label")) { out += number(target()); p += 5; }
        else { out += char(*p >= 'A' && *p <= 'Z' ? *p + 32 : *p); ++p; }
    }
    return out;
}

}  // namespace nue::legacy::sh::isa
