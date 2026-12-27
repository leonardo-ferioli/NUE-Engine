#include "isa/isa.hpp"

#include <cstdio>

namespace nue::legacy::sm83::isa {
namespace {

struct Fields { unsigned x, y, z, p, q; };
constexpr Fields fields(unsigned op) { return {op >> 6 & 3, op >> 3 & 7, op & 7, op >> 4 & 3, op >> 3 & 1}; }

const char* const kReg[] = {"B", "C", "D", "E", "H", "L", "(HL)", "A"};
const char* const kPair[] = {"BC", "DE", "HL", "SP"};
const char* const kStackPair[] = {"BC", "DE", "HL", "AF"};
const char* const kCondition[] = {"NZ", "Z", "NC", "C"};
const char* const kAlu[] = {"ADD A,", "ADC A,", "SUB A,", "SBC A,", "AND A,", "XOR A,", "OR A,", "CP A,"};
const char* const kRotate[] = {"RLC", "RRC", "RL", "RR", "SLA", "SRA", "SWAP", "SRL"};

bool missing(unsigned op) {
    switch (op) {
        case 0xD3: case 0xDB: case 0xDD: case 0xE3: case 0xE4: case 0xEB: case 0xEC: case 0xED: case 0xF4: case 0xFC: case 0xFD: return true;
        default: return false;
    }
}

Row plain(unsigned flags, unsigned length, unsigned cycles, unsigned taken = 0) {
    return {uint16_t(flags | kExists), uint8_t(length), uint8_t(cycles), uint8_t(taken ? taken : cycles)};
}

}  // namespace

Row row(unsigned op) {
    const Fields f = fields(op);
    const unsigned memory = f.z == 6;
    if (op & 0x100) {
        if (!memory) return plain(0, 2, 2);
        return f.x == 1 ? plain(kReads, 2, 3) : plain(kReads | kWrites, 2, 4);
    }
    if (missing(op) || op == 0xCB) return {};
    if (op == 0x76) return plain(kStops, 1, 1);
    if (f.x == 1) return f.z == 6 ? plain(kReads, 1, 2) : f.y == 6 ? plain(kWrites, 1, 2) : plain(0, 1, 1);
    if (f.x == 2) return memory ? plain(kReads, 1, 2) : plain(0, 1, 1);
    if (f.x == 0) switch (f.z) {
        case 0:
            if (f.y == 0) return plain(0, 1, 1);
            if (f.y == 1) return plain(kWrites, 3, 5);
            if (f.y == 2) return plain(kStops, 2, 1);
            return f.y == 3 ? plain(kJump | kRelative, 2, 3) : plain(kJump | kRelative | kConditional, 2, 2, 3);
        case 1: return f.q ? plain(0, 1, 2) : plain(0, 3, 3);
        case 2: return plain(f.q ? kReads : kWrites, 1, 2);
        case 3: return plain(0, 1, 2);
        case 4: case 5: return f.y == 6 ? plain(kReads | kWrites, 1, 3) : plain(0, 1, 1);
        case 6: return f.y == 6 ? plain(kWrites, 2, 3) : plain(0, 2, 2);
        default: return plain(0, 1, 1);
    }
    switch (f.z) {
        case 0:
            if (f.y < 4) return plain(kReturn | kConditional, 1, 2, 5);
            if (f.y == 4) return plain(kWrites | kHigh, 2, 3);
            if (f.y == 6) return plain(kReads | kHigh, 2, 3);
            return plain(0, 2, f.y == 5 ? 4 : 3);
        case 1:
            if (!f.q) return plain(0, 1, 3);
            return f.p < 2 ? plain(kReturn, 1, 4) : f.p == 2 ? plain(kJump | kIndirect, 1, 1) : plain(0, 1, 2);
        case 2:
            if (f.y < 4) return plain(kJump | kConditional, 3, 3, 4);
            if (f.y == 4) return plain(kWrites | kHigh, 1, 2);
            if (f.y == 6) return plain(kReads | kHigh, 1, 2);
            return plain(f.y == 5 ? kWrites : kReads, 3, 4);
        case 3: return f.y == 0 ? plain(kJump, 3, 4) : plain(0, 1, 1);
        case 4: return plain(kCall | kConditional, 3, 3, 6);
        case 5: return f.q ? plain(kCall, 3, 6) : plain(0, 1, 4);
        case 6: return plain(0, 2, 2);
        default: return plain(kCall, 1, 4);
    }
}

std::string text(unsigned op) {
    const Fields f = fields(op);
    using S = std::string;
    if (op & 0x100) {
        if (f.x == 0) return S(kRotate[f.y]) + " " + kReg[f.z];
        return S(f.x == 1 ? "BIT " : f.x == 2 ? "RES " : "SET ") + char('0' + f.y) + "," + kReg[f.z];
    }
    if (missing(op) || op == 0xCB) return {};
    if (op == 0x76) return "HALT";
    if (f.x == 1) return S("LD ") + kReg[f.y] + "," + kReg[f.z];
    if (f.x == 2) return S(kAlu[f.y]) + kReg[f.z];
    static const char* const kIndirectPair[] = {"(BC)", "(DE)", "(HL+)", "(HL-)"};
    static const char* const kLow[] = {"NOP", "LD (n16),SP", "STOP", "JR e8"};
    static const char* const kOnA[] = {"RLCA", "RRCA", "RLA", "RRA", "DAA", "CPL", "SCF", "CCF"};
    if (f.x == 0) switch (f.z) {
        case 0: return f.y < 4 ? S(kLow[f.y]) : S("JR ") + kCondition[f.y - 4] + ",e8";
        case 1: return f.q ? S("ADD HL,") + kPair[f.p] : S("LD ") + kPair[f.p] + ",n16";
        case 2: return f.q ? S("LD A,") + kIndirectPair[f.p] : S("LD ") + kIndirectPair[f.p] + ",A";
        case 3: return S(f.q ? "DEC " : "INC ") + kPair[f.p];
        case 4: return S("INC ") + kReg[f.y];
        case 5: return S("DEC ") + kReg[f.y];
        case 6: return S("LD ") + kReg[f.y] + ",n8";
        default: return kOnA[f.y];
    }
    static const char* const kHigh0[] = {"LDH (n8),A", "ADD SP,e8", "LDH A,(n8)", "LD HL,SP+e8"};
    static const char* const kHigh1[] = {"RET", "RETI", "JP HL", "LD SP,HL"};
    static const char* const kHigh2[] = {"LDH (C),A", "LD (n16),A", "LDH A,(C)", "LD A,(n16)"};
    char vector[8];
    switch (f.z) {
        case 0: return f.y < 4 ? S("RET ") + kCondition[f.y] : S(kHigh0[f.y - 4]);
        case 1: return f.q ? S(kHigh1[f.p]) : S("POP ") + kStackPair[f.p];
        case 2: return f.y < 4 ? S("JP ") + kCondition[f.y] + ",n16" : S(kHigh2[f.y - 4]);
        case 3: return f.y == 0 ? "JP n16" : f.y == 6 ? "DI" : "EI";
        case 4: return S("CALL ") + kCondition[f.y] + ",n16";
        case 5: return f.q ? S("CALL n16") : S("PUSH ") + kStackPair[f.p];
        case 6: return S(kAlu[f.y]) + "n8";
        default: std::snprintf(vector, sizeof vector, "RST %02X", f.y * 8); return vector;
    }
}

uint16_t Instruction::target() const {
    if (flags & kRelative) return uint16_t(next() + int8_t(operand));
    if ((opcode & 0xC7) == 0xC7) return uint16_t(opcode & 0x38);                  // RST
    return operand;
}

std::string Instruction::text() const {
    std::string t = isa::text(opcode);
    if (t.empty()) t = "DB n8";
    char value[8];
    const auto put = [&](const char* hole, const char* format, unsigned v) {
        const size_t at = t.find(hole);
        if (at == std::string::npos) return false;
        std::snprintf(value, sizeof value, format, v);
        t.replace(at, std::char_traits<char>::length(hole), value);
        return true;
    };
    if (flags & kRelative) { put("e8", "%04X", target()); return t; }
    if (!put("n16", "%04X", operand) && !put("n8", "%02X", flags ? operand & 0xFFu : opcode & 0xFFu)) put("e8", "%02X", operand & 0xFFu);
    return t;
}

Instruction decode(uint16_t address, const uint8_t bytes[3]) {
    Instruction i;
    i.address = address;
    i.opcode = bytes[0] == 0xCB ? uint16_t(0x100 | bytes[1]) : bytes[0];
    const Row r = row(i.opcode);
    i.flags = r.flags;
    i.length = r.length ? r.length : 1;
    if (bytes[0] != 0xCB) i.operand = i.length == 3 ? uint16_t(bytes[2] << 8 | bytes[1]) : i.length == 2 ? bytes[1] : uint16_t(0);
    return i;
}

}  // namespace nue::legacy::sm83::isa
